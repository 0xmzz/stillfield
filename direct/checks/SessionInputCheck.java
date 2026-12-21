package dev.stillfield.direct;

public final class SessionInputCheck {
    private static void expect(boolean ok){if(!ok)throw new AssertionError();}
    public static void main(String[] args){
        expect(SessionInput.opening(false,1));
        expect(!SessionInput.opening(true,1));
        expect(!SessionInput.opening(false,5));
        expect(!SessionInput.opening(false,400));
        for(String event:new String[]{"tap","pinch"}){
            expect(SessionInput.campTools(event,1.77f,0));
            expect(!SessionInput.campTools(event,0,0));
            expect(!SessionInput.campTools(event,1.77f,-.69f));
            expect(!SessionInput.campTools(event,Float.NaN,0));
            expect(!SessionInput.campTools("down",1.77f,0));
            expect(!SessionInput.intentional(event,0,0));
            expect(!SessionInput.intentional(event,-1.77f,0));
            expect(!SessionInput.intentional(event,1.77f,.7f));
            expect(!SessionInput.intentional(event,99,99));
        }
        expect(!SessionInput.campTools("hold",1.77f,0));
        expect(!SessionInput.intentional("pinch",1.77f,0));
        expect(!SessionInput.intentional("tap",1.77f,0));
        expect(SessionInput.intentional("hold",1.77f,0));
        float scale=5.5f/SessionInputCheck.HUD_W;
        expect(SessionInput.correction(-500*scale, (448-642)*scale)==SessionInput.CORRECTION_IN);
        expect(SessionInput.correction(500*scale, (448-642)*scale)==SessionInput.CORRECTION_OUT);
        expect(SessionInput.correction(0,0)==SessionInput.CORRECTION_NONE);
        expect(SessionInput.correction(0,-.69f)==SessionInput.CORRECTION_NONE);
        expect(SessionInput.correction(-1.79f,0)==SessionInput.CORRECTION_NONE);
        expect(SessionInput.correction(1.79f,0)==SessionInput.CORRECTION_NONE);
        expect(SessionInput.correction(1.79f,-.69f)==SessionInput.CORRECTION_OUT);
        expect(SessionInput.correction(-1.79f,-.69f)==SessionInput.CORRECTION_IN);
        expect(SessionInput.correction(1.79f,Float.NaN)==SessionInput.CORRECTION_NONE);
        expect(!SessionInput.intentional("hold",1.79f,-.69f));
        expect(SessionInput.correctionAction("down"));
        expect(!SessionInput.correctionAction("tap"));
        expect(!SessionInput.correctionAction("pinch"));
        expect(!SessionInput.correctionAction("hold"));
        System.out.println("Menu target, calibration cancel and opening time gates passed");
    }
    private static final float HUD_W=1536f;
}
