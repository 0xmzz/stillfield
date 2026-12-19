package dev.stillfield.direct;

/** Offline preview timeline and the shared order of the four films. */
final class Afterglow {
    static final String[] NAMES={"First Breath","Dissolution","Transcendence","Revelation"};
    static final int INTRO=12000, PART=20000, LENGTH=INTRO+PART*3, X=1270,Y=800, HALF_W=169,HALF_H=50;
    static int clip(int serial){return serial<=0?-1:(serial-1)%NAMES.length;}
    private long started=-1;
    private final int offset;
    Afterglow(){this(true);}
    Afterglow(boolean films){offset=films?0:INTRO;}
    int introDuration(){return INTRO-offset;}
    private boolean chart;
    void start(long now,boolean showChart){started=now;chart=showChart;}
    boolean running(){return started>=0;}
    void stop(){started=-1;}
    boolean results(){return chart;}
    int elapsed(long now){return !running()?LENGTH:(int)Math.min(LENGTH,offset+Math.max(0,now-started));}
    int index(long now){
        int t=elapsed(now);
        return t<INTRO?0:1+(t-INTRO)/PART;
    }
    private int within(int t){return t<INTRO?t:(t-INTRO)%PART;}
    int nextTick(long now){
        int t=elapsed(now), age=within(t);
        if(t>=LENGTH)return 0;
        return (age<3000?3000:t<INTRO?INTRO:PART)-age;
    }
    boolean finished(long now){return elapsed(now)>=LENGTH;}
    boolean showName(long now){return !finished(now)&&within(elapsed(now))<3000;}
    boolean exit(String action,float x,float y,long now){
        if(!running()||now-started<400)return false;
        if("hold".equals(action))return true;
        float px=768+x*1536f/5.5f,py=448-y*1536f/5.5f;
        return ("tap".equals(action)||"pinch".equals(action))&&
               Math.abs(px-X)<=HALF_W&&Math.abs(py-Y)<=HALF_H;
    }
}
