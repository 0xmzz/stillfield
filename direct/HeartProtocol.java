package dev.stillfield.direct;

import java.util.UUID;

/** Parser for the Bluetooth SIG Heart Rate Service. */
final class HeartProtocol {
    static final UUID SERVICE = UUID.fromString("0000180d-0000-1000-8000-00805f9b34fb");
    static final UUID MEASUREMENT = UUID.fromString("00002a37-0000-1000-8000-00805f9b34fb");
    static final UUID CCC = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
    static final int FRESH_MS = 5000;

    static final class Reading {
        final int bpm;
        final Boolean contact;
        Reading(int bpm, Boolean contact) { this.bpm = bpm; this.contact = contact; }
    }

    private HeartProtocol() {}

    static Reading parse(byte[] packet, int offset, int length) {
        if (packet == null || offset < 0 || length < 2 || offset > packet.length - length) return null;
        int flags = packet[offset] & 255;
        int p = offset + 1;
        int bpm;
        if ((flags & 1) != 0) {
            if (length < 3) return null;
            bpm = (packet[p] & 255) | ((packet[p + 1] & 255) << 8);
        } else bpm = packet[p] & 255;
        if (bpm < 1 || bpm > 240) return null;
        Boolean contact = (flags & 4) != 0 ? Boolean.valueOf((flags & 2) != 0) : null;
        return new Reading(bpm, contact);
    }

    static Reading parse(byte[] packet) { return packet == null ? null : parse(packet, 0, packet.length); }

    static boolean fresh(long nowElapsed, long lastElapsed) {
        return lastElapsed > 0 && nowElapsed >= lastElapsed && nowElapsed - lastElapsed < FRESH_MS;
    }

    // Some straps put only a local name in the first advertisement.
    // This is a discovery hint only. HeartLink still requires the SIG
    // service, measurement characteristic and enabled notifications.
    static boolean candidate(String name, boolean advertisesHeartRate) {
        if (advertisesHeartRate) return true;
        String id = safeName(name).toLowerCase(java.util.Locale.ROOT);
        if (id.contains("whoop")) return true;
        if (id.startsWith("garmin ")) id = id.substring(7).trim();
        return id.equals("hrm") || id.startsWith("hrm-") || id.startsWith("hrm ");
    }

    static String safeName(String name) {
        if (name == null) return "Heart-rate device";
        String s = name.replaceAll("[\\r\\n\\t]", " ").trim();
        if (s.length() > 28) s = s.substring(0, 28).trim();
        return s.length() == 0 ? "Heart-rate device" : s;
    }
}
