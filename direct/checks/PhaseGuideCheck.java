package dev.stillfield.direct;

public final class PhaseGuideCheck {
    private static void expect(String actual,String prefix) {
        if (prefix.isEmpty()?!actual.isEmpty():!actual.startsWith(prefix))
            throw new AssertionError("Expected "+prefix+", got "+actual);
    }
    public static void main(String[] args) {
        PhaseGuide guide=new PhaseGuide();
        expect(guide.update(0,1,0,"breathing",false,false,false,0,false),"Settle");
        expect(guide.update(2000,1,1,"breathing",true,false,true,.4f,false),"Settle");
        expect(guide.update(5600,1,1,"breathing",true,false,false,0,false),"Explore");
        expect(guide.update(6700,1,2,"breathing",true,false,true,.82f,false),"Stronger");
        expect(guide.update(7500,1,2,"breathing",true,false,false,0,false),"Stronger");
        expect(guide.update(11750,1,2,"breathing",true,false,false,0,false),"Ease");
        expect(guide.update(12600,1,3,"breathing",true,false,true,.19f,false),"Softer");
        expect(guide.update(13200,1,3,"breathing",true,true,true,1,false),"");
        expect(guide.update(17500,1,3,"breathing",true,false,false,0,false),"");
        expect(guide.update(18000,1,3,"serene",true,false,false,0,false),"Serene");
        expect(guide.update(25000,1,3,"serene",true,false,false,0,false),"");
        expect(guide.update(28000,1,3,"return",true,false,true,.94f,false),"Return");
        expect(guide.update(30000,1,3,"hold",true,false,false,0,false),"After the inhale");
        expect(guide.update(31500,1,3,"hold",true,false,false,0,true),"Quiet again");
        expect(guide.update(32500,1,3,"release",true,false,true,.2f,false),"Release");
        expect(guide.update(34000,1,3,"rest",true,false,false,0,false),"Rest");
        expect(guide.update(42500,2,0,"breathing",true,false,true,.6f,false),"New set");
        expect(guide.update(50000,2,1,"breathing",true,false,true,.66f,false),"");
        guide.reset();
        expect(guide.update(55000,1,0,"breathing",false,true,false,0,false),"");
        expect(guide.update(56000,1,0,"breathing",false,false,false,0,false),"Settle");
        System.out.println("PASS: 18 phase and signal checks");
    }
}
