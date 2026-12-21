package dev.stillfield.direct;

import android.Manifest;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanRecord;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Handler;
import android.os.SystemClock;
import java.util.ArrayList;

/** Foreground-only link to a selected Bluetooth LE Heart Rate Service. */
final class HeartLink {
    interface Listener { void sample(int bpm, long atElapsedRealtimeMs); }

    private static final long SCAN_MS = 14000L;
    private static final long CONNECT_MS = 12000L;
    private static final int MAX_RETRIES = 3;
    private static final String PREFS = "heart-link-v1";
    private static final String ADDRESS = "selected-address";

    private final Context app;
    private final Handler main;
    private final Runnable changed;
    private final Listener listener;
    private final SharedPreferences prefs;
    private final ArrayList<Candidate> candidates = new ArrayList<>();
    private BluetoothAdapter adapter;
    private BluetoothLeScanner scanner;
    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic measurement;
    private Runnable scanStop, connectTimeout, staleCheck, retryRun;
    private ScanCallback activeScanCallback;
    private boolean foreground, scanning, enabled, closed;
    private boolean descriptorPending;
    private int scanEpoch, connectionEpoch, retries, stableSamples;
    private long lastSample, streamStartedAt;
    private String selectedAddress;
    private String state = "Off";

    private static final class Candidate {
        final BluetoothDevice device;
        final String name;
        Candidate(BluetoothDevice device, String name) { this.device = device; this.name = name; }
    }

    HeartLink(Context context, Handler handler, Runnable onChanged, Listener sampleListener) {
        app = context.getApplicationContext();
        main = handler;
        changed = onChanged;
        listener = sampleListener;
        prefs = app.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        selectedAddress = prefs.getString(ADDRESS, null);
        enabled = selectedAddress != null && selectedAddress.length() > 0;
        try {
            BluetoothManager manager = (BluetoothManager) app.getSystemService(Context.BLUETOOTH_SERVICE);
            adapter = manager == null ? null : manager.getAdapter();
        } catch (RuntimeException ignored) {
            adapter = null;
        }
    }

    void foreground(boolean active) {
        if (closed || foreground == active) return;
        foreground = active;
        if (!active) {
            cancelScan();
            candidates.clear();
            disconnect();
            clearSample();
            setState(enabled?"Paused":"Off");
        } else if (enabled && selectedAddress != null) {
            reconnect();
        }
    }

    void scan() {
        if (closed || !foreground) return;
        candidates.clear();
        if (!hasPermission(Manifest.permission.BLUETOOTH_SCAN) || !hasPermission(Manifest.permission.BLUETOOTH_CONNECT)) {
            setState("Allow Nearby devices"); return;
        }
        try {
            if (adapter == null || !adapter.isEnabled()) { setState("Enable Bluetooth"); return; }
            cancelScan();
            // Setup is only available outside a session. Keep scan status
            // separate from the previous stream and suspend its retries.
            disconnect();
            clearSample();
            final int token = ++scanEpoch;
            scanner = adapter.getBluetoothLeScanner();
            if (scanner == null) { setState("Heart rate unavailable"); return; }
            final ScanCallback callback = new ScanCallback() {
                @Override public void onScanResult(int callbackType, ScanResult result) {
                    main.post(() -> addCandidate(token, this, result));
                }
                @Override public void onScanFailed(int errorCode) {
                    main.post(() -> endScan(token, this, "Heart rate unavailable"));
                }
            };
            activeScanCallback = callback;
            scanning = true;
            setState("Searching…");
            ScanSettings settings = new ScanSettings.Builder()
                .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build();
            // Match on the advertised service or a heart sensor name, then
            // require the actual Heart Rate Service before accepting data.
            scanner.startScan(null, settings, callback);
            scanStop = new Runnable() { @Override public void run() {
                if (token == scanEpoch && callback == activeScanCallback) cancelScan();
            }};
            main.postDelayed(scanStop, SCAN_MS);
        } catch (RuntimeException error) {
            if (scanner != null && activeScanCallback != null && hasPermission(Manifest.permission.BLUETOOTH_SCAN)) {
                try { scanner.stopScan(activeScanCallback); } catch (RuntimeException ignored) {}
            }
            scanning = false;
            activeScanCallback = null;
            setState("Enable Bluetooth");
        }
    }

    void cancelScan() {
        ++scanEpoch;
        if (scanStop != null) { main.removeCallbacks(scanStop); scanStop = null; }
        ScanCallback callback = activeScanCallback;
        activeScanCallback = null;
        boolean wasScanning = scanning;
        scanning = false;
        if (scanner != null && wasScanning && callback != null && hasPermission(Manifest.permission.BLUETOOTH_SCAN)) {
            try { scanner.stopScan(callback); } catch (RuntimeException ignored) {}
        }
        if (wasScanning && state.startsWith("Searching"))
            setState(candidates.isEmpty() ? "No heart-rate device" : "Choose a device");
    }

    private void endScan(int token, ScanCallback callback, String result) {
        if (token != scanEpoch || callback != activeScanCallback || !scanning) return;
        cancelScan();
        if (result != null) setState(result);
    }

    String[] choices() {
        String[] result = new String[Math.min(4, candidates.size())];
        for (int i = 0; i < result.length; i++) result[i] = candidates.get(i).name;
        return result;
    }

    void leaveSearch() {
        cancelScan();
        candidates.clear();
        if (enabled) reconnect();
        else setState("Off");
    }

    void choose(int index) {
        if (closed || !foreground || index < 0 || index >= candidates.size()) return;
        Candidate candidate = candidates.get(index);
        final String address;
        try { address = candidate.device.getAddress(); }
        catch (SecurityException error) { setState("Enable Bluetooth"); return; }
        selectedAddress = address;
        enabled = true;
        prefs.edit().putString(ADDRESS, address).apply();
        cancelScan();
        candidates.clear();
        retries = 0;
        connect(candidate.device);
    }

    boolean enabled() { return enabled; }

    void reconnect() {
        retries = 0;
        trySaved();
    }

    private void trySaved() {
        if (closed || !foreground || !enabled || selectedAddress == null || adapter == null) return;
        if (!hasPermission(Manifest.permission.BLUETOOTH_CONNECT)) { setState("Allow Nearby devices"); return; }
        if (gatt != null) return;
        try {
            if (!adapter.isEnabled()) { setState("Enable Bluetooth"); return; }
            connect(adapter.getRemoteDevice(selectedAddress));
        } catch (RuntimeException error) { setState("Search to reconnect"); }
    }

    void forget() {
        enabled = false;
        selectedAddress = null;
        prefs.edit().remove(ADDRESS).apply();
        cancelScan();
        candidates.clear();
        disconnect();
        clearSample();
        setState("Off");
    }

    boolean scanning() { return scanning; }
    String status() {
        if (state.endsWith(" bpm") && !HeartProtocol.fresh(SystemClock.elapsedRealtime(), lastSample))
            return "Signal lost";
        return state;
    }

    void close() {
        if (closed) return;
        closed = true;
        foreground = false;
        cancelScan();
        candidates.clear();
        disconnect();
        clearSample();
    }

    private boolean hasPermission(String permission) {
        try {
            return Build.VERSION.SDK_INT < 23 || app.checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED;
        } catch (RuntimeException error) { return false; }
    }

    private void connect(final BluetoothDevice device) {
        if (device == null || closed || !foreground || !hasPermission(Manifest.permission.BLUETOOTH_CONNECT)) return;
        disconnect();
        clearSample();
        final int token = ++connectionEpoch;
        String display;
        try { display = HeartProtocol.safeName(device.getName()); }
        catch (RuntimeException error) { display = "Heart-rate device"; }
        setState("Connecting · " + display);
        try {
            BluetoothGattCallback callback = callbackFor(token);
            gatt = Build.VERSION.SDK_INT >= 23
                ? device.connectGatt(app, false, callback, BluetoothDevice.TRANSPORT_LE)
                : device.connectGatt(app, false, callback);
            if (gatt == null) { failConnection(token, null); return; }
            connectTimeout = () -> { if (isCurrent(gatt, token) && (measurement == null || descriptorPending)) failConnection(token, gatt); };
            main.postDelayed(connectTimeout, CONNECT_MS);
        } catch (RuntimeException error) {
            failConnection(token, null);
        }
    }

    private void disconnect() {
        ++connectionEpoch;
        measurement = null;
        descriptorPending = false;
        streamStartedAt = 0;
        stableSamples = 0;
        removeTimers();
        BluetoothGatt old = gatt;
        gatt = null;
        if (old != null) {
            try { old.disconnect(); } catch (RuntimeException ignored) {}
            try { old.close(); } catch (RuntimeException ignored) {}
        }
    }

    private void removeTimers() {
        if (connectTimeout != null) { main.removeCallbacks(connectTimeout); connectTimeout = null; }
        if (staleCheck != null) { main.removeCallbacks(staleCheck); staleCheck = null; }
        if (retryRun != null) { main.removeCallbacks(retryRun); retryRun = null; }
    }

    private boolean isCurrent(BluetoothGatt callbackGatt, int token) {
        return !closed && foreground && callbackGatt != null && callbackGatt == gatt && token == connectionEpoch;
    }

    private void failConnection(int token, BluetoothGatt callbackGatt) {
        if (callbackGatt != null && !isCurrent(callbackGatt, token)) return;
        disconnect();
        clearSample();
        if (foreground && enabled && retries < MAX_RETRIES) {
            retries++;
            setState("Reconnecting…");
            retryRun = () -> { retryRun = null; trySaved(); };
            main.postDelayed(retryRun, 400L * retries);
        } else setState("Signal lost");
    }

    private void clearSample() {
        if (lastSample == 0) return;
        lastSample = 0;
        if (!closed && listener != null) listener.sample(0, SystemClock.elapsedRealtime());
    }

    private void setState(String value) {
        if (closed) return;
        state = value;
        if (changed != null) main.post(() -> { if (!closed) changed.run(); });
    }

    private void read(int token, BluetoothGatt callbackGatt, BluetoothGattCharacteristic characteristic,
                      byte[] value, long atElapsed) {
        if (!isCurrent(callbackGatt, token) || measurement == null || characteristic != measurement ||
                descriptorPending || !HeartProtocol.fresh(SystemClock.elapsedRealtime(),atElapsed)) return;
        HeartProtocol.Reading reading = HeartProtocol.parse(value);
        if (reading == null || Boolean.FALSE.equals(reading.contact)) {
            stableSamples = 0;
            if(lastSample!=0)streamStartedAt=SystemClock.elapsedRealtime();
            clearSample();
            scheduleStale(token, callbackGatt);
            setState("Waiting for heart rate");
            return;
        }
        lastSample = atElapsed;
        scheduleStale(token, callbackGatt);
        if (++stableSamples >= 3) retries = 0;
        if (listener != null) listener.sample(reading.bpm, atElapsed);
        setState(reading.bpm + " bpm");
    }

    private void scheduleStale(final int token, final BluetoothGatt callbackGatt) {
        if (staleCheck != null) main.removeCallbacks(staleCheck);
        // Expire relative to receipt, independent of the UI or polling cadence.
        long due = lastSample == 0 ? streamStartedAt + CONNECT_MS : lastSample + HeartProtocol.FRESH_MS;
        staleCheck = () -> {
            if (isCurrent(callbackGatt, token)) failConnection(token, callbackGatt);
        };
        main.postDelayed(staleCheck, Math.max(0, due - SystemClock.elapsedRealtime()));
    }

    private BluetoothGattCallback callbackFor(final int token) {
        return new BluetoothGattCallback() {
            @Override public void onConnectionStateChange(BluetoothGatt callbackGatt, int status, int newState) {
                main.post(() -> {
                    if (!isCurrent(callbackGatt, token)) return;
                    if (status == BluetoothGatt.GATT_SUCCESS && newState == BluetoothGatt.STATE_CONNECTED) {
                        setState("Connected · finding sensor");
                        try {
                            if (!callbackGatt.discoverServices()) failConnection(token, callbackGatt);
                        } catch (RuntimeException error) { failConnection(token, callbackGatt); }
                    } else failConnection(token, callbackGatt);
                });
            }

            @Override public void onServicesDiscovered(BluetoothGatt callbackGatt, int status) {
                main.post(() -> {
                    if (!isCurrent(callbackGatt, token)) return;
                    if (status != BluetoothGatt.GATT_SUCCESS) { failConnection(token, callbackGatt); return; }
                    BluetoothGattService service;
                    try { service = callbackGatt.getService(HeartProtocol.SERVICE); }
                    catch (RuntimeException error) { failConnection(token, callbackGatt); return; }
                    measurement = service == null ? null : service.getCharacteristic(HeartProtocol.MEASUREMENT);
                    descriptorPending = measurement != null;
                    if (measurement == null || !subscribe(callbackGatt, measurement)) failConnection(token, callbackGatt);
                });
            }

            @Override public void onDescriptorWrite(BluetoothGatt callbackGatt, BluetoothGattDescriptor descriptor, int status) {
                main.post(() -> {
                    if (!isCurrent(callbackGatt, token) || !descriptorPending || descriptor == null || !HeartProtocol.CCC.equals(descriptor.getUuid())) return;
                    if (status != BluetoothGatt.GATT_SUCCESS) { failConnection(token, callbackGatt); return; }
                    descriptorPending = false;
                    if (connectTimeout != null) { main.removeCallbacks(connectTimeout); connectTimeout = null; }
                    streamStartedAt = SystemClock.elapsedRealtime();
                    lastSample = 0;
                    stableSamples = 0;
                    setState("Waiting for heart rate");
                    scheduleStale(token, callbackGatt);
                });
            }

            @Override public void onCharacteristicChanged(BluetoothGatt callbackGatt, BluetoothGattCharacteristic characteristic) {
                byte[] snapshot = characteristic == null ? null : characteristic.getValue();
                if (snapshot != null) snapshot = snapshot.clone();
                final byte[] value = snapshot;
                final long at = SystemClock.elapsedRealtime();
                main.post(() -> read(token, callbackGatt, characteristic, value, at));
            }

            @Override public void onCharacteristicChanged(BluetoothGatt callbackGatt, BluetoothGattCharacteristic characteristic, byte[] value) {
                final byte[] snapshot = value == null ? null : value.clone();
                final long at = SystemClock.elapsedRealtime();
                main.post(() -> read(token, callbackGatt, characteristic, snapshot, at));
            }
        };
    }

    private boolean subscribe(BluetoothGatt callbackGatt, BluetoothGattCharacteristic characteristic) {
        try {
            if (!callbackGatt.setCharacteristicNotification(characteristic, true)) return false;
            BluetoothGattDescriptor descriptor = characteristic.getDescriptor(HeartProtocol.CCC);
            if (descriptor == null) return false;
            if (Build.VERSION.SDK_INT >= 33)
                return callbackGatt.writeDescriptor(descriptor, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE) == BluetoothGatt.GATT_SUCCESS;
            descriptor.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
            return callbackGatt.writeDescriptor(descriptor);
        } catch (RuntimeException error) {
            setState("Enable Bluetooth");
            return false;
        }
    }

    private void addCandidate(int token, ScanCallback callback, ScanResult result) {
        try {
            if (closed || !foreground || !scanning || token != scanEpoch || callback != activeScanCallback || result == null || result.getDevice() == null) return;
            ScanRecord record = result.getScanRecord();
            String name = record == null ? null : record.getDeviceName();
            if (name == null) {
                try { name = result.getDevice().getName(); } catch (RuntimeException ignored) {}
            }
            String safe = HeartProtocol.safeName(name);
            android.os.ParcelUuid service = new android.os.ParcelUuid(HeartProtocol.SERVICE);
            boolean hrs = record != null && ((record.getServiceUuids() != null &&
                record.getServiceUuids().contains(service)) || record.getServiceData(service) != null);
            if (!HeartProtocol.candidate(safe, hrs)) return;
            String address;
            try { address = result.getDevice().getAddress(); } catch (RuntimeException error) { return; }
            for (Candidate candidate : candidates) {
                try { if (candidate.device.getAddress().equals(address)) return; }
                catch (RuntimeException ignored) { return; }
            }
            if (candidates.size() < 4) candidates.add(new Candidate(result.getDevice(), safe));
            setState("Choose a device");
        } catch (RuntimeException ignored) {
            // A revoked scan permission can surface asynchronously in a result callback.
        }
    }
}
