package dev.stillfield.direct;

import java.util.Arrays;

/**
 * A one-minute, non-looping integration score. It is intentionally separate
 * from the breath cues so its timing cannot become another instruction.
 * The three 20-second movements crossfade continuously.
 */
final class AfterglowScore {
    static final int RATE = 24000;
    static final int SECONDS = 60;
    private static final long TOTAL = (long) RATE * SECONDS;
    private static final double STEP = 2 * Math.PI / RATE;
    private long sample;
    private boolean active;
    private double[] phase = new double[8];
    private double filteredNoise;
    private int seed = 0x4e91a2d7;

    void start() {
        sample = 0;
        active = true;
        Arrays.fill(phase, 0);
        filteredNoise = 0;
        seed = 0x4e91a2d7;
    }

    void stop() {
        active = false;
        sample = TOTAL;
    }

    boolean done() { return !active; }
    long samplesRendered() { return sample; }

    private static double advance(double p, double hz) {
        p += STEP * hz;
        p %= 2 * Math.PI;
        return p;
    }

    private double noise() {
        seed = seed * 1664525 + 1013904223;
        return seed / 2147483648.0;
    }

    private static double smooth(double x) {
        x = Math.max(0, Math.min(1, x));
        return x * x * (3 - 2 * x);
    }

    private static double cross(double t, double centre) {
        return smooth((t - (centre - 3.2)) / 6.4);
    }

    private static double chime(double time, double period, double hz, double phase) {
        if (time < 0) return 0;
        double age = time - Math.floor(time / period) * period;
        double envelope = Math.exp(-age * 1.15) * smooth(Math.min(1, age / .045));
        return envelope * (Math.sin(phase + 2 * Math.PI * hz * age)
            + .27 * Math.sin(phase + 2 * Math.PI * hz * 2.01 * age));
    }

    void render(short[] out) {
        Arrays.fill(out, (short) 0);
        if (!active) return;
        for (int i = 0; i + 1 < out.length; i += 2) {
            if (sample >= TOTAL) { active = false; break; }
            double t = (double) sample / RATE;
            double a = cross(t, 20), b = cross(t, 40);

            // Dissolution: low mirror-like fifths, with a slow water swell.
            double sea = .18 * Math.sin(phase[0]) + .105 * Math.sin(phase[1]);
            phase[0] = advance(phase[0], 110);
            phase[1] = advance(phase[1], 164.81 + .18 * Math.sin(t * .09));
            sea += .04 * Math.sin(phase[2]);
            phase[2] = advance(phase[2], 220);

            // Transcendence: an open suspended chord with overtone movement.
            double rings = .14 * Math.sin(phase[3]) + .085 * Math.sin(phase[4])
                + .045 * Math.sin(phase[5]);
            phase[3] = advance(phase[3], 130.81);
            phase[4] = advance(phase[4], 196.00 + .25 * Math.sin(t * .07));
            phase[5] = advance(phase[5], 261.63);

            // Revelation: warmer major-sixth colour, still deliberately slow.
            double dawn = .15 * Math.sin(phase[6]) + .105 * Math.sin(phase[7])
                + .05 * Math.sin(phase[5]);
            phase[6] = advance(phase[6], 146.83);
            phase[7] = advance(phase[7], 220);

            double bed = sea * (1 - a)
                + rings * a * (1 - b) + dawn * b;
            double chimes = a * (1 - b) * (.055 * chime(t - 20, 7.7, 523.25, .6)
                + .035 * chime(t - 20, 11.9, 659.25, 2.2))
                + b * (.05 * chime(t - 40, 8.8, 587.33, 1.1)
                + .028 * chime(t - 40, 13.7, 783.99, 2.9));
            filteredNoise += (noise() * .018 - filteredNoise) * .0035;
            double wash = filteredNoise * (.40 + .18 * Math.sin(t * .11));
            double motion = .96 + .04 * Math.sin(t * .17);
            double fadeIn = smooth(t / 5.0);
            double fadeOut = smooth((SECONDS - t) / 6.0);
            double gain = .36 * fadeIn * fadeOut;
            double pan = .06 * Math.sin(t * .13) + .025 * Math.sin(t * .037);
            double left = (bed + chimes + wash) * (1 + pan) * motion * gain;
            double right = (bed + chimes * .92 + wash * .9) * (1 - pan) * motion * gain;
            out[i] = pcm(left);
            out[i + 1] = pcm(right);
            sample++;
        }
        if (sample >= TOTAL) active = false;
    }

    private static short pcm(double value) {
        return (short) Math.max(-10000, Math.min(10000, Math.round(32767 * value)));
    }
}
