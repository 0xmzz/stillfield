package dev.stillfield.direct;

/** Optional captions only. Never change detection, timers, audio or the session journal. */
final class PhaseGuide {
    private int set, lastCount;
    private float peak, reference;
    private int samples;
    private String previous="", contrast="";
    private long started, changed, contrastAt;
    private boolean stronger, softer;

    void reset() {
        set=0; previous=""; contrast=""; samples=lastCount=0;
        peak=reference=0; stronger=softer=false;
    }

    String update(long now,int round,int count,String stage,boolean heard,boolean unreliable,
                  boolean active,float sound,boolean estimated) {
        if(round!=set) {
            reset(); set=round; started=now;
        }
        if(!stage.equals(previous)) {
            previous=stage; changed=now; contrast=""; peak=0;
        }
        if(unreliable) {
            peak=0; lastCount=count; contrast="";
            return "";
        }
        // Respond to differences across accepted breaths, never an instantaneous dip
        // between strokes. Sound is relative microphone intensity, not lung volume.
        if("breathing".equals(stage)) {
            if(heard && active && Float.isFinite(sound)) peak=Math.max(peak,Math.min(1,sound));
            if(count>lastCount && peak>.04f) {
                if(samples>0 && now-started>=5500 && contrast.isEmpty()) {
                    if(!stronger && peak>reference+.15f) {
                        contrast="Stronger breath  ·  Notice the flames bend and the coals brighten.";
                        stronger=true;
                    } else if(!softer && peak<reference-.15f) {
                        contrast="Softer breath  ·  Let your breathing find its own rhythm.";
                        softer=true;
                    }
                    contrastAt=now;
                }
                reference=samples==0?peak:.64f*reference+.36f*peak;
                samples++; peak=0;
            }
            lastCount=count;
            if(!contrast.isEmpty() && now-contrastAt>=5000)contrast="";
            if(!contrast.isEmpty())return contrast;
            long age=now-started;
            if(age<5500)return round==1?"Settle in  ·  Breathe normally. A gentle exhale moves the fire."
                :"New set  ·  Stay at a pace that feels easy.";
            if(round==1 && age<11500)return "Explore  ·  Notice how softer and fuller breaths change the fire.";
            if(round==1 && age<17500)return "Ease  ·  Let your breath soften. There is no need to pause.";
            return "";
        }
        lastCount=count;
        if(now-changed>=6000)return "";
        if("serene".equals(stage))return "Serene  ·  The fire settles. Breathe whenever you want.";
        if("return".equals(stage))return "Return  ·  Let the next breath come naturally.";
        if("hold".equals(stage))return estimated?"Quiet again  ·  Keep breathing comfortably."
            :"After the inhale  ·  Let the air out whenever you like.";
        if("release".equals(stage))return "Release  ·  Let your shoulders relax as the air flows out.";
        if("rest".equals(stage))return "Rest  ·  This set is over. Stay here or start again when ready.";
        return "";
    }
}
