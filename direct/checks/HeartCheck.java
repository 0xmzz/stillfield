package dev.stillfield.direct;

/** Pure parser and freshness checks for the native heart-rate link. */
public final class HeartCheck {
    private static void ok(boolean value, String message) { if (!value) throw new AssertionError(message); }
    public static void main(String[] args) {
        HeartProtocol.Reading eight = HeartProtocol.parse(new byte[]{0, 72});
        ok(eight != null && eight.bpm == 72 && eight.contact == null, "8-bit measurement");
        HeartProtocol.Reading sixteen = HeartProtocol.parse(new byte[]{7, (byte)0xb4, 0});
        ok(sixteen != null && sixteen.bpm == 180 && Boolean.TRUE.equals(sixteen.contact), "16-bit measurement");
        ok(HeartProtocol.parse(new byte[]{4, 0}) == null, "zero rejected");
        ok(HeartProtocol.parse(new byte[]{4, (byte)241}) == null, "high BPM rejected");
        ok(HeartProtocol.parse(new byte[]{1, 72}) == null, "truncated 16-bit rejected");
        ok(HeartProtocol.parse(new byte[]{6, 72}) != null && Boolean.TRUE.equals(HeartProtocol.parse(new byte[]{6, 72}).contact), "contact bit");
        ok(HeartProtocol.parse(new byte[]{99, 4, 72}, 1, 2).bpm == 72, "offset parser");
        ok(HeartProtocol.fresh(10000, 6000), "fresh edge");
        ok(!HeartProtocol.fresh(10000, 5000), "five seconds is stale");
        ok(!HeartProtocol.fresh(10001, 4000), "stale edge");
        ok("Heart-rate device".equals(HeartProtocol.safeName("\n\t")), "safe fallback");
        ok(HeartProtocol.candidate(null, true), "unnamed sensor advertises heart rate");
        ok(HeartProtocol.candidate("Other brand watch", true), "any advertised HRS");
        ok(HeartProtocol.candidate("Garmin HRM-Dual 123", false), "Garmin strap name");
        ok(HeartProtocol.candidate("HRM-Pro Plus", false), "name without brand");
        ok(HeartProtocol.candidate("hrm 200", false), "space-separated name");
        ok(HeartProtocol.candidate("WHOOP 4.0", false), "existing WHOOP discovery");
        ok(!HeartProtocol.candidate("Garmin Edge", false), "unrelated Garmin device");
        ok(!HeartProtocol.candidate(null, false), "no evidence of HRS");
        ok(!HeartProtocol.candidate("HRMonitor stand", false), "unrelated prefix");
        HeartProtocol.Reading rr = HeartProtocol.parse(new byte[]{0x1e, 83, 1, 0, (byte)0xab, 2});
        ok(rr != null && rr.bpm == 83 && Boolean.TRUE.equals(rr.contact), "energy and RR fields");
        ok(Boolean.FALSE.equals(HeartProtocol.parse(new byte[]{4, 73}).contact), "strap off skin");
        System.out.println("HeartProtocol discovery, measurements, contact and freshness OK");
    }
}
