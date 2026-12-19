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
        System.out.println("HeartProtocol: 8/16-bit, contact, malformed, bounds, offset and stale checks OK");
    }
}
