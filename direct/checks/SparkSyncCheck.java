package dev.stillfield.direct;

/** Checks the deterministic burst schedule without requiring Android audio. */
public final class SparkSyncCheck {
    private static final double[] TIMES={2.40,8.60,14.70,23.90,31.70,42.80,50.10,58.60};
    private static void check(boolean ok,String message){if(!ok)throw new AssertionError(message);}
    public static void main(String[] args){
        for(double at:TIMES){
            check(WaveMixer.sparkPulseAt(at,at)>.99,"event peak missing "+at);
            check(WaveMixer.sparkPulseAt(at+.6,at)<.001,"event tail too long "+at);
        }
        check(Math.abs(WaveMixer.sparkPulseAt(0,58.60)-WaveMixer.sparkPulseAt(64,58.60))<1e-12,
                "clock wrap is not continuous");
        WaveMixer first=new WaveMixer(false),second=new WaveMixer(false);
        first.camp(true,.32f,.72f,0);second.camp(true,.32f,.72f,0);
        short[] a=new short[960],b=new short[960];
        for(int i=0;i<60;i++){first.render(0,a);second.render(0,b);
            for(int j=0;j<a.length;j++)check(a[j]==b[j],"deterministic audio diverged");}
        for(short v:a)check(Math.abs((int)v)<=9000,"limiter exceeded");
        // Same deterministic ambience in all streams. Change only when the
        // samples will reach the listener. Compare left vs right snap energy.
        boolean[] leftSide={true,false,true,false,true,false,false,true};
        for(int k=0;k<TIMES.length;k++){
            WaveMixer event=new WaveMixer(false),control=new WaveMixer(false);
            event.camp(true,.25f,.75f,0);control.camp(true,.25f,.75f,0);
            long[] difference={0,0};
            for(int j=-10;j<6;j++){
                long now=Math.round(1.e9*(TIMES[k]+j*.02-.04));
                event.presentAt(now,960);
                control.presentAt(now+900000000L,960);
                event.render(0,a);control.render(0,b);
                for(int l=0;l<a.length;l++){
                    int d=a[l]-b[l];
                    if(j< -1)check(d==0,"premature spark at "+j);
                    difference[l%2]+=(long)d*d;
                    check(Math.abs((int)a[l])<9000,"spark out of range");
                }
            }
            check(difference[0]+difference[1]>10000,"no audible spark "+k);
            check((difference[0]>difference[1])==leftSide[k],"wrong side "+k);
        }
        System.out.printf("PASS deterministic spark schedule · %d events · wrap and audio lockstep%n",TIMES.length);
    }
}
