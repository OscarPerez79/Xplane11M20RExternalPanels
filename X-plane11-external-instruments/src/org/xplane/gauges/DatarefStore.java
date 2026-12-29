package org.xplane.gauges;

import java.io.BufferedReader;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.atomic.AtomicBoolean;

public class DatarefStore {

    // Mapa thread-safe: clau = nom del dataref, valor = darrer valor llegit
    private final Map<String, String> values = new ConcurrentHashMap<>();

    // Estat del fil lector
    private final AtomicBoolean running = new AtomicBoolean(false);
    private Thread readerThread;
    private final String fifoPath;

    public DatarefStore(String fifoPath) {
        this.fifoPath = fifoPath;
    }

    /**
     * Arrenca el fil lector. El fil és daemon perquè no impedeixi
     * que la JVM acabi si la resta de fils moren.
     */
    public void start() {
        if (!running.compareAndSet(false, true)) {
            return; // ja estava en marxa
        }
        readerThread = new Thread(this::readLoop, "fifo-reader");
        readerThread.setDaemon(true);
        readerThread.start();
    }

    public void stop() {
        running.set(false);
        if (readerThread != null) {
            readerThread.interrupt();
        }
    }

    /**
     * Bucle de lectura de la FIFO.
     */
    private void readLoop() {
        // Obrim en mode "rw" per evitar el bloqueig de open() quan
        // l'altre extrem no ha obert l'escriptura encara.
        try (RandomAccessFile raf = new RandomAccessFile(fifoPath, "rw");
             FileInputStream fis = new FileInputStream(raf.getFD());
             BufferedReader br = new BufferedReader(
                     new InputStreamReader(fis, StandardCharsets.UTF_8))) {

            String line;
            while (running.get() && (line = br.readLine()) != null) {
                parseLine(line);
            }
        } catch (IOException e) {
            if (running.get()) {
                System.err.println("Error llegint FIFO: " + e.getMessage());
            }
        }
    }

    /**
     * Parseja una línia "clau=valor" i actualitza el mapa.
     * Ignora línies buides o mal formades.
     */
    private void parseLine(String line) {
        int eq = line.indexOf('=');
        if (eq <= 0) {
            return;
        }
        String key = line.substring(0, eq).trim();
        String value = line.substring(eq + 1).trim();
        if (!key.isEmpty()) {
            values.put(key, value);
        }
    }

    /**
     * Retorna el darrer valor d'un dataref com a String, o null.
     */
    public String get(String dataref) {
        return values.get(dataref);
    }

    /**
     * Retorna el darrer valor com a double, o NaN si no existeix
     * o no es pot parsejar.
     */
    public double getDouble(String dataref) {
        String v = values.get(dataref);
        if (v == null) {
            return Double.NaN;
        }
        try {
            return Double.parseDouble(v);
        } catch (NumberFormatException e) {
            return Double.NaN;
        }
    }

    /**
     * Retorna una còpia del mapa (útil per depurar o per a la UI).
     */
    public Map<String, String> snapshot() {
        return Map.copyOf(values);
    }

    // ---------- Main de prova ----------
    public static void main(String[] args) throws Exception {
        String fifo = args.length > 0 ? args[0] : "/tmp/xplane.fifo";
        DatarefStore store = new DatarefStore(fifo);
        store.start();

        // Bucle de mostra per consola
        while (true) {
            Thread.sleep(500);
            double ias = store.getDouble(
                    "sim/cockpit2/gauges/indicators/airspeed_kts_pilot");
            System.out.printf("IAS = %.2f kt%n", ias);
        }
    }
}