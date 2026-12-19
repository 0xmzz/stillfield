package dev.stillfield.direct;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.nio.file.Paths;

/** Desktop verification for the post-session integration score. */
public final class AfterglowCheck {
    public static void main(String[] args) throws Exception {
        AfterglowScore score = new AfterglowScore();
        short[] frame = new short[960];
        ByteBuffer pcm = ByteBuffer.allocate(AfterglowScore.RATE * AfterglowScore.SECONDS * 4)
            .order(ByteOrder.LITTLE_ENDIAN);
        double[] rms = new double[60];
        int[] peaks = new int[60];
        double stereoDifference = 0;
        score.start();
        for (int second = 0; second < 60; second++) {
            double sum = 0;
            int peak = 0;
            for (int tick = 0; tick < 50; tick++) {
                score.render(frame);
                for (short value : frame) {
                    int magnitude = Math.abs((int) value);
                    peak = Math.max(peak, magnitude);
                    sum += (double) value * value;
                    pcm.putShort(value);
                }
                for (int i = 0; i + 1 < frame.length; i += 2)
                    stereoDifference += Math.abs(frame[i] - frame[i + 1]);
            }
            rms[second] = Math.sqrt(sum / (AfterglowScore.RATE * 2));
            peaks[second] = peak;
            if (peak > 10000) throw new AssertionError("clipping at " + second + "s");
        }
        if (!score.done()) throw new AssertionError("score did not finish");
        score.render(frame);
        for (short value : frame) if (value != 0) throw new AssertionError("tail after finish");
        if (rms[0] >= rms[5] || rms[59] >= rms[54]) throw new AssertionError("fade envelope");
        if (rms[20] == rms[40] || rms[30] == rms[50]) throw new AssertionError("movement did not evolve");
        if (stereoDifference < 100000) throw new AssertionError("stereo movement absent");
        if (peaks[20] < 300 || peaks[40] < 300) throw new AssertionError("silent movement");
        score.start();
        score.render(frame);
        score.stop();
        score.render(frame);
        for (short value : frame) if (value != 0) throw new AssertionError("stop was not immediate");
        if (args.length > 0) Files.write(Paths.get(args[0]), pcm.array());
        System.out.printf("Afterglow OK, rms 0/5/20/40/54/59 = %.1f/%.1f/%.1f/%.1f/%.1f/%.1f%n",
            rms[0], rms[5], rms[20], rms[40], rms[54], rms[59]);
    }
}
