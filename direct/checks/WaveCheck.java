package dev.stillfield.direct;

import java.io.*;
import java.nio.*;
import java.nio.file.*;

/** Render the two production routes with the same timeline as Preview waves. */
public final class WaveCheck {
    private static final int RATE=WaveMixer.RATE;
    private static void check(boolean ok,String message){if(!ok)throw new AssertionError(message);}
    private static short[] render(boolean phones){
        WaveMixer m=new WaveMixer(phones);
        short[] frame=new short[960], all=new short[RATE*30*2];
        int offset=0;
        for(int tick=0;tick<30*50;tick++){
            m.render(tick<750?1:tick<1415?2:0,frame);
            System.arraycopy(frame,0,all,offset,frame.length);
            offset+=frame.length;
        }
        check(m.idle(),"release has ended");
        return all;
    }
    private static short[] renderPassages(boolean phones){
        WaveMixer m=new WaveMixer(phones);
        short[] frame=new short[960], all=new short[RATE*16*2];
        int offset=0;
        for(int tick=0;tick<16*50;tick++){
            double sec=tick/50.0;
            int cue=sec<4?1:sec<5?0:sec<9?1:sec<10?0:sec<14?1:0;
            m.render(cue,frame);
            System.arraycopy(frame,0,all,offset,frame.length);offset+=frame.length;
        }
        check(m.idle(),"passage variation release has ended");
        return all;
    }
    private static double rms(short[] a,double from,double to){
        double sum=0;
        int i=2*(int)(from*RATE),end=2*(int)(to*RATE),n=end-i;
        for(;i<end;i++)sum+=(double)a[i]*a[i];
        return Math.sqrt(sum/n)/32768.;
    }
    // Project the actual rendered signal onto a frequency, without reading
    // synthesizer state. Integer windows isolate the steady carriers.
    private static double magnitude(short[] a,int channel,int second,int hz){
        double re=0,im=0;
        for(int i=0;i<6*RATE;i++){
            double x=a[(i+second*RATE)*2+channel]/32768.;
            double p=2*Math.PI*hz*i/RATE;
            re+=x*Math.cos(p);im+=x*Math.sin(p);
        }
        return Math.hypot(re,im)/(3*RATE);
    }
    private static double difference(short[] a,double first,double second,boolean phones){
        int startA=(int)(first*RATE)*2,startB=(int)(second*RATE)*2;
        int count=2*RATE;
        double sum=0;
        for(int i=0;i<count;i+=2){
            double x=a[startA+i]/32768.0,y=a[startB+i]/32768.0;
            sum+=Math.abs(x-y);
        }
        return sum/(count/2);
    }
    private static void verifyVariation(boolean phones){
        short[] a=renderPassages(phones);
        // Compare equal points inside successive Serene passages. The mixer
        // keeps its noise continuous, so this catches a stuck voicing cursor.
        double d12=difference(a,1.0,6.0,phones),d23=difference(a,6.0,11.0,phones);
        System.out.printf("%s passage deltas %.5f / %.5f%n",phones?"Headphones":"Speakers",d12,d23);
        check(d12>.001&&d23>.001,"successive passages are identical");
    }
    private static void verify(short[] a,boolean phones){
        double mid=rms(a,4,26);int peak=0,hits=0;
        for(int i=0;i<a.length;i++){
            int v=Math.abs((int)a[i]);
            peak=Math.max(peak,v);
            if(v==9000)hits++;
            if(!phones&&(i&1)==0)check(a[i]==a[i+1],"centered speaker bed");
        }
        System.out.printf("%s RMS %.5f, peak %d, limited %d, attack %.5f -> %.5f -> %.5f%n",
            phones?"Headphones":"Speakers",mid,peak,hits,rms(a,0,.4),rms(a,1,1.5),rms(a,3,4));
        check(peak<=9000&&hits<a.length/10000&&mid>.01&&mid<.09,"bounded level");
        check(rms(a,0,.4)<mid*.11&&rms(a,1,1.5)<mid*.84&&rms(a,3,4)>mid*.45,"slow onset");
        check(rms(a,14.9,15.1)>mid*.25&&rms(a,16,16.3)>mid*.25,"continuous transition");
        check(rms(a,29.9,30)==0 && rms(a,29.3,29.5)<mid*.5,"fade to silence");
        if(phones){
            for(int t:new int[]{5,20}){
                int hz=t==5?186:183;
                double left=magnitude(a,0,t,180),right=magnitude(a,1,t,hz);
                check(left>.008&&right>.008&&right>3*magnitude(a,1,t,369-hz),"stereo carrier "+hz);
                System.out.printf("Stereo %d s, 180 / %d Hz magnitudes %.4f, %.4f%n",t,hz,left,right);
            }
        }
    }
    private static byte[] bytes(short[] pcm){
        ByteBuffer b=ByteBuffer.allocate(pcm.length*2).order(ByteOrder.LITTLE_ENDIAN);
        b.asShortBuffer().put(pcm);return b.array();
    }
    private static void wav(Path path,byte[] data)throws IOException{
        ByteBuffer h=ByteBuffer.allocate(44).order(ByteOrder.LITTLE_ENDIAN);
        h.put("RIFF".getBytes("US-ASCII")).putInt(data.length+36).put("WAVEfmt ".getBytes("US-ASCII"));
        h.putInt(16).putShort((short)1).putShort((short)2).putInt(RATE).putInt(RATE*4);
        h.putShort((short)4).putShort((short)16).put("data".getBytes("US-ASCII")).putInt(data.length);
        try(OutputStream out=Files.newOutputStream(path)){out.write(h.array());out.write(data);}
    }
    public static void main(String[] args)throws Exception{
        verifyVariation(false);verifyVariation(true);
        short[] speakers=render(false),phones=render(true);
        verify(speakers,false);verify(phones,true);
        wav(Paths.get(args[0]),bytes(speakers));
        wav(Paths.get(args[1]),bytes(phones));
        Files.write(Paths.get(args[2]),bytes(speakers));
    }
}
