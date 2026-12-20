package dev.stillfield.direct;

import java.io.*;
import java.nio.file.*;
import java.util.*;

/** Host check for the real shore loop and its 64-second presentation clock. */
public final class SurfCheck {
    private static short[] read(Path path) throws IOException {
        byte[] b=Files.readAllBytes(path);
        if((b.length&3)!=0)throw new AssertionError("unaligned stereo PCM");
        short[] out=new short[b.length/2];
        for(int i=0;i<out.length;i++)out[i]=(short)((b[i*2]&255)|((b[i*2+1]&255)<<8));
        return out;
    }
    private static void write(Path path,short[] data) throws IOException {
        byte[] b=new byte[data.length*2];
        for(int i=0;i<data.length;i++){b[i*2]=(byte)data[i];b[i*2+1]=(byte)(data[i]>>8);}
        Files.write(path,b);
    }
    private static double rms(short[] a,int from,int to){
        double p=0;int n=0;
        for(int i=Math.max(0,from*WaveMixer.RATE*2);i<Math.min(a.length,to*WaveMixer.RATE*2);i+=2){p+=(double)a[i]*a[i]+(double)a[i+1]*a[i+1];n+=2;}
        return Math.sqrt(p/Math.max(1,n))/32768.;
    }
    public static void main(String[] args)throws Exception {
        if(args.length<2)throw new IllegalArgumentException("SurfCheck surf154.pcm output.pcm [ten.pcm] [headphones]");
        short[] source=read(Paths.get(args[0]));
        if(source.length!=64*WaveMixer.RATE*2)throw new AssertionError("expected 64 seconds");
        double seam=0;
        for(int c=0;c<2;c++)seam=Math.max(seam,Math.abs(source[c]-source[source.length-2+ c])/32768.);
        if(seam>.025)throw new AssertionError("loop seam is audible: "+seam);
        boolean phones=args.length>3&&args[3].equals("headphones");
        WaveMixer mixer=new WaveMixer(phones);
        mixer.setSurfSamples(source);mixer.surf(true);
        mixer.setFireSamples(read(Paths.get("direct/fire1.pcm")),read(Paths.get("direct/fire2.pcm")));
        mixer.camp(true,0.f,.45f,0.f);
        short[] out=new short[64*WaveMixer.RATE*2],chunk=new short[960];
        for(int n=0;n<64*50;n++){
            mixer.presentAt(64_000_000_000L-40_000_000L+20_000_000L*n,960);
            mixer.render(0,chunk);System.arraycopy(chunk,0,out,n*960,960);
        }
        double level=rms(out,5,59);
        if(level<.006||level>.12)throw new AssertionError("unexpected mix RMS "+level);
        write(Paths.get(args[1]),out);
        if(args.length>2)write(Paths.get(args[2]),Arrays.copyOf(out,10*WaveMixer.RATE*2));
        int peak=0;for(short v:out)peak=Math.max(peak,Math.abs((int)v));
        if(peak>=9000)throw new AssertionError("clipping in mix");
        // Confirm that the queued samples straddling second 64 stay aligned
        // with the recording. Headphones are the transparent stereo route.
        WaveMixer clock=new WaveMixer(true);clock.setSurfSamples(source);clock.surf(true);
        for(int n=0;n<100;n++){
            clock.presentAt(63_560_000_000L+20_000_000L*n,960);
            clock.render(0,chunk);
            if(n>24){
                int pos=(n-20)*960;
                for(int i=0;i<chunk.length;i+=7)
                    if(Math.abs(chunk[i]-.35*source[pos+i])>3)throw new AssertionError("queue or wrap drift");
            }
        }
        clock.surf(false);
        for(int n=0;n<30;n++)clock.render(0,chunk);
        for(short v:chunk)if(v!=0)throw new AssertionError("mute tail");
        clock.reset();clock.surf(true);
        for(int n=0;n<50;n++){
            clock.presentAt(40_000_000_000L+20_000_000L*n,0);
            clock.render(0,chunk);
        }
        if(Math.abs(chunk[0]-.35*source[40*48000+49*960])>3)throw new AssertionError("resume position");
        clock.presentAt(52_100_000_000L,0);
        clock.render(0,chunk);
        if(Math.abs(chunk[1]-.35*source[41*48000+1])>3)throw new AssertionError("jump without fade");
        System.out.printf("PASS 64s shore loop Â· input seam %.5f Â· mixed RMS %.5f Â· peak %d%n",seam,level,peak);
    }
}
