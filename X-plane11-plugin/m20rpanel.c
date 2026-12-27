#define LIN 1
#define IBM 0
#define APL 0

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>

#include "XPLMPlugin.h"
#include "XPLMDataAccess.h"
#include "XPLMProcessing.h"
#include "XPLMUtilities.h"

/* ========== Configuració ========== */
#define FIFO_PATH "/tmp/xplane_datarefs.fifo"
#define MAX_DATAREFS 16

/*

sim/cockpit2/gauges/indicators/airspeed_kts_pilot
*/

/* ========== Estructures globals ========== */
typedef struct {
    XPLMDataRef ref;
    const char *name;
    int type;  /* 0=float, 1=int, 2=double */
} DataRefEntry;

static DataRefEntry g_datarefs[MAX_DATAREFS];
static int g_dataref_count = 0;
static int g_fifo_fd = -1;
static XPLMFlightLoopID g_flight_loop_id = NULL;

/* ========== Funció auxiliar: crear/obrir FIFO ========== */
static int fifo_open(void)
{
    /* Si la FIFO no existeix, crear-la */
    if (access(FIFO_PATH, F_OK) == -1) {
        if (mkfifo(FIFO_PATH, 0666) == -1) {
            XPLMDebugString("FIFO: no s'ha pogut crear la named pipe\n");
            return -1;
        }
    }

    /* Obrir en mode no bloquejant per escriptura.
       Si no hi ha lector, open() retornarà -1 amb ENXIO.
       Utilitzem O_WRONLY | O_NONBLOCK per evitar bloquejos. */
    g_fifo_fd = open(FIFO_PATH, O_WRONLY | O_NONBLOCK);
    if (g_fifo_fd == -1) {
        if (errno == ENXIO) {
            /* No hi ha lector connectat; això és normal al principi.
               No és un error fatal, simplement no escrivim res. */
            return -1;
        }
        XPLMDebugString("FIFO: error obrint la named pipe\n");
        return -1;
    }
    return 0;
}

/* ========== Callback del flight loop: llegir i escriure ========== */
static float flight_loop_callback(
    float inElapsedSinceLastCall,
    float inElapsedTimeSinceLastFlightLoop,
    int inCounter,
    void *inRefcon)
{
    /* Si la FIFO no està oberta, intentar obrir-la de nou */
    if (g_fifo_fd == -1) {
        if (fifo_open() == -1) {
            return 1.0f;  /* Reintentar en 1 segon */
        }
    }

    /* Construir la línia de sortida: "nom=valor\n" per a cada Dataref */
    char buffer[2048];
    int offset = 0;

    for (int i = 0; i < g_dataref_count; i++) {
        DataRefEntry *entry = &g_datarefs[i];
        if (entry->ref == NULL) continue;

        int written = 0;
        if (entry->type == 0) {
            float val = XPLMGetDataf(entry->ref);
            written = snprintf(buffer + offset, sizeof(buffer) - offset,
                               "%s=%.6f\n", entry->name, val);
        } else if (entry->type == 1) {
            int val = XPLMGetDatai(entry->ref);
            written = snprintf(buffer + offset, sizeof(buffer) - offset,
                               "%s=%d\n", entry->name, val);
        } else if (entry->type == 2) {
            double val = XPLMGetDatad(entry->ref);
            written = snprintf(buffer + offset, sizeof(buffer) - offset,
                               "%s=%.10f\n", entry->name, val);
        }

        if (written > 0 && offset + written < (int)sizeof(buffer)) {
            offset += written;
        }
    }

    /* Escriure a la FIFO (no bloquejant) */
    if (offset > 0 && g_fifo_fd != -1) {
        ssize_t n = write(g_fifo_fd, buffer, offset);
        if (n == -1) {
            if (errno == EPIPE) {
                /* El lector s'ha desconnectat; tancar i reintentar més tard */
                close(g_fifo_fd);
                g_fifo_fd = -1;
            }
        }
    }

    return 0.15f;  /* Executar cada 0.15 segon (freqüència inicial) */
}

/* ========== Callbacks obligatoris del plugin ========== */

PLUGIN_API int XPluginStart(
    char *outName,
    char *outSig,
    char *outDesc)
{
    strcpy(outName, "FIFO DataRef Writer");
    strcpy(outSig, "oscar.xplane.xplane11m20rexternalpanels");
    strcpy(outDesc, "Escriu Datarefs d'X-Plane a una named pipe de Linux");

    /* --- Registrar Datarefs (exemple; es modificaran en la segona iteració) --- */
    /* Per ara només un exemple: latitud, longitud, altitud */
    g_datarefs[0].name = "sim/flightmodel/position/latitude";
    g_datarefs[0].ref  = XPLMFindDataRef(g_datarefs[0].name);
    g_datarefs[0].type = 2;  /* double */
    g_dataref_count++;

    g_datarefs[1].name = "sim/flightmodel/position/longitude";
    g_datarefs[1].ref  = XPLMFindDataRef(g_datarefs[1].name);
    g_datarefs[1].type = 2;
    g_dataref_count++;

    g_datarefs[2].name = "sim/flightmodel/position/elevation";
    g_datarefs[2].ref  = XPLMFindDataRef(g_datarefs[2].name);
    g_datarefs[2].type = 0;  /* float */
    g_dataref_count++;
    
    g_datarefs[3].name = "sim/cockpit2/gauges/indicators/airspeed_kts_pilot";
    g_datarefs[3].ref  = XPLMFindDataRef(g_datarefs[3].name);
    g_datarefs[3].type = 0;  /* float */
    g_dataref_count++;

    /* --- Registrar flight loop --- */
    XPLMCreateFlightLoop_t params;
    params.structSize = sizeof(params);
    params.phase = xplm_FlightLoop_Phase_AfterFlightModel;
    params.callbackFunc = flight_loop_callback;
    params.refcon = NULL;

    g_flight_loop_id = XPLMCreateFlightLoop(&params);
    if (g_flight_loop_id == NULL) {
        XPLMDebugString("FIFO: no s'ha pogut crear el flight loop\n");
        return 0;
    }

    XPLMScheduleFlightLoop(g_flight_loop_id, 1.0f, 1);

    /* Intentar obrir la FIFO al principi (pot fallar si no hi ha lector) */
    fifo_open();

    return 1;
}

PLUGIN_API void XPluginStop(void)
{
    if (g_flight_loop_id != NULL) {
        XPLMDestroyFlightLoop(g_flight_loop_id);
        g_flight_loop_id = NULL;
    }
    if (g_fifo_fd != -1) {
        close(g_fifo_fd);
        g_fifo_fd = -1;
    }
}

PLUGIN_API void XPluginDisable(void)
{
    if (g_flight_loop_id != NULL) {
        XPLMScheduleFlightLoop(g_flight_loop_id, 0.0f, 1);  /* Aturar */
    }
}

PLUGIN_API int XPluginEnable(void)
{
    if (g_flight_loop_id != NULL) {
        XPLMScheduleFlightLoop(g_flight_loop_id, 1.0f, 1);  /* Reprendre */
    }
    return 1;
}

PLUGIN_API void XPluginReceiveMessage(
    XPLMPluginID inFrom,
    int inMsg,
    void *inParam)
{
    /* No cal gestionar missatges per ara */
}