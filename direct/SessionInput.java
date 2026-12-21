package dev.stillfield.direct;

// The hand or controller ray intersects the same six-metre plane as the HUD.
// A resting pinch, even a long one, must not summon the Session menu.
final class SessionInput {
    static final int CORRECTION_NONE=0, CORRECTION_IN=1, CORRECTION_OUT=2;
    static final int OFFSET=500, TARGET_Y=642, HALF_WIDTH=154, HALF_HEIGHT=46;
    static boolean opening(boolean ever,double seconds){
        return !ever && seconds>=0 && seconds<5;
    }
    static boolean atTools(float x,float y){
        return Math.abs(x-1.77f)<=.52f && Math.abs(y)<=.34f;
    }
    static boolean intentional(String action,float x,float y){
        return "hold".equals(action)&&atTools(x,y);
    }

    static boolean campTools(String action,float x,float y){
        // A long hold is never a Campfire menu command. It is easy to leave a
        // hand closed while breathing, and treating that hold as a click made
        // the Tools panel reappear during otherwise quiet phases. The menu is
        // opened only by the short release generated for a deliberate pinch or
        // controller tap over the button.
        return ("pinch".equals(action)||"tap".equals(action))&&atTools(x,y);
    }
    // Sample on press, before the time spent pinching can shift the tempo.
    static int correction(float x,float y){
        float px=x*1536f/5.5f, py=896f*.5f-y*1536f/5.5f;
        if(!(Math.abs(py-TARGET_Y)<=HALF_HEIGHT))return CORRECTION_NONE;
        if(Math.abs(px+OFFSET)<=HALF_WIDTH)return CORRECTION_IN;
        if(Math.abs(px-OFFSET)<=HALF_WIDTH)return CORRECTION_OUT;
        return CORRECTION_NONE;
    }
    static boolean correctionAction(String action){
        return "down".equals(action);
    }
}
