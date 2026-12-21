package dev.stillfield.direct;

/** Small deterministic check for Campfire's phase-dependent, non-pulsed bed. */
public final class CampPhaseSoundCheck {
    private static double rms(short[] a,int from,int to){
        double sum=0;int n=0;
        int rate=WaveMixer.RATE;
        for(int i=Math.max(0,from*rate*2);i<Math.min(a.length,to*rate*2);i+=2){
            double x=a[i]/32768.;sum+=x*x;n++;
        }
        return Math.sqrt(sum/Math.max(1,n));
    }
    private static short[] render(String stage){
        WaveMixer m=new WaveMixer(false);m.camp(true,.08f,.72f,0,.05f,0,stage);
        short[] out=new short[WaveMixer.RATE*3*2],chunk=new short[960];
        for(int i=0;i<out.length;i+=chunk.length){m.render(0,chunk);System.arraycopy(chunk,0,out,i,chunk.length);}
        return out;
    }
    private static void check(boolean ok,String message){if(!ok)throw new AssertionError(message);}
    public static void main(String[] args){
        short[] breathe=render("breathing"), serene=render("serene"), hold=render("hold"), rest=render("rest");
        double a=rms(breathe,2,3), b=rms(serene,2,3), c=rms(hold,2,3), d=rms(rest,2,3);
        System.out.printf("raw phases rms breathing=%.5f serene=%.5f hold=%.5f rest=%.5f%n",a,b,c,d);
        check(a>0 && b>0 && c>0 && d>0,"phase bed is silent");
        check(c<a*.90,"full hold did not create quiet space");
        check(Math.abs(b-d)>a*.005,"serene and rest collapsed to the same treatment");
        for(short[] track:new short[][]{breathe,serene,hold,rest})
            for(short sample:track)check(Math.abs(sample)<=9000,"mixer exceeded ceiling");
        WaveMixer off=new WaveMixer(false);off.camp(false,0,0,0,0,0,"hold");
        short[] silent=new short[WaveMixer.RATE*2];off.render(0,silent);
        for(short sample:silent)check(sample==0,"disabled mixer emitted audio");
        System.out.printf("camp phases rms breathing=%.5f serene=%.5f hold=%.5f rest=%.5f%n",a,b,c,d);
    }
}
