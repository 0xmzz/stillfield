package dev.stillfield.direct;

import android.graphics.*;
import android.os.SystemClock;
import java.util.Arrays;
import org.json.*;

final class Hud {
    static final int W=1536,H=896;
    final Bitmap bitmap=Bitmap.createBitmap(W,H,Bitmap.Config.ARGB_8888);
    private final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG|Paint.SUBPIXEL_TEXT_FLAG);
    private final Canvas c=new Canvas(bitmap);
    private final Typeface face=Typeface.create("sans-serif-medium",Typeface.NORMAL);
    private final Typeface title=Typeface.create("serif",Typeface.NORMAL);
    private static final int CREAM=0xffffedc5,WHITE=0xffedf8ff,MIST=0xffb5dce1;
    private static final int[] PHASE_COLORS={0xff91e4ce,0xff8dcaff,0xffffce80,0xffff9e88,0xffffebad,0xffc7b9ef};
    private static final String[] PHASES={"Breathing","Serene","Inhale","Full hold","Release","Rest"};
    private static int phaseIndex(String s){
        return "rest".equals(s)?5:"release".equals(s)?4:"hold".equals(s)?3:
            "return".equals(s)?2:"serene".equals(s)?1:0;
    }
    private static final int CX=W/2;
    private String previous="";
    private int rows;
    private boolean correctionEnabled,correctionReady;
    private String corrected="",correctionNote="";
    boolean begin(String key){
        if(previous.equals(key))return false;
        previous=key;bitmap.eraseColor(Color.TRANSPARENT);rows=0;
        return true;
    }
    void invalidate(){previous="";}
    void corrections(boolean enabled,String label,String note){
        corrections(enabled,enabled,label,note);
    }
    void corrections(boolean enabled,boolean ready,String label,String note){
        correctionEnabled=enabled;
        correctionReady=ready;
        corrected=label==null?"":label;
        correctionNote=note==null?"":note;
    }
    void rect(float l,float t,float r,float b,float radius,int color){
        p.setShader(null);p.setColor(color);p.setStyle(Paint.Style.FILL);p.clearShadowLayer();
        c.drawRoundRect(l,t,r,b,radius,radius,p);
    }
    private void shadow(int center,int half){
        p.setShader(new LinearGradient(0,center-half,0,center+half,
            new int[]{0,0x99021422,0xc0031522,0x96031422,0},new float[]{0,.26f,.50f,.74f,1}, Shader.TileMode.CLAMP));
        p.setStyle(Paint.Style.FILL);p.setAlpha(255);p.clearShadowLayer();
        c.drawRect(0,center-half,W,center+half,p);p.setShader(null);
    }
    void line(float x,float y,float endX,float endY,float width,int color){
        p.setShader(null);p.clearShadowLayer();p.setStrokeCap(Paint.Cap.ROUND);
        p.setStrokeWidth(width);p.setColor(color);c.drawLine(x,y,endX,endY,p);
    }
    void dot(float x,float y,float radius,int color){
        p.setShader(null);p.clearShadowLayer();p.setStyle(Paint.Style.FILL);p.setColor(color);
        c.drawCircle(x,y,radius,p);
    }
    void text(String s,int x,int y,int size,int width,int color,boolean serif){
        if(s==null||s.isEmpty())return;
        p.setStyle(Paint.Style.FILL);p.setColor(color);
        p.setTextAlign(Paint.Align.CENTER);p.setTypeface(serif?title:face);p.setTextSize(size);
        float w=p.measureText(s);
        if(w>width)p.setTextSize(size*width/w);
        p.setShadowLayer(7,0,3,0xff03101d);
        c.drawText(s,x,y-(p.descent()+p.ascent())/2,p);p.clearShadowLayer();
    }
    boolean idle(String headline,String hint,String secondary){
        if(!begin("i"+headline+hint+secondary))return false;
        shadow(106,122);text("Stillfield Direct",CX,102,86,1024,CREAM,true);
        shadow(769,133);text(headline,CX,717,54,1430,WHITE,false);
        text(hint,CX,781,40,1420,CREAM,false);text(secondary,CX,839,35,1420,MIST,false);
        return true;
    }
    // Drawing and hand hit detection share geometry on the welcome screen.
    static final int CONNECT=1, OPTIONS=2, CAMPFIRE=3;
    private static final int ACTION_X=494,ACTION_Y=443,ACTION_W=217,ACTION_H=81;
    static int quickHit(float x,float y){
        float dx=x*W/5.5f,dy=H*.5f-y*W/5.5f-ACTION_Y;
        if(Math.abs(dy)<=ACTION_H&&Math.abs(dx)<=ACTION_W)return CAMPFIRE;
        if(Math.abs(dy)<=ACTION_H+6&&Math.abs(Math.abs(dx)-ACTION_X)<=ACTION_W+6)
            return dx<0?CONNECT:OPTIONS;
        return 0;
    }
    private void action(int x,String label,String detail,boolean band){
        rect(x-ACTION_W,ACTION_Y-ACTION_H,x+ACTION_W,ACTION_Y+ACTION_H,42,
            band?0xf21e4957:0xf2133041);
        text(label,x,ACTION_Y-23,43,ACTION_W*2-40,band?CREAM:WHITE,false);
        text(detail,x,ACTION_Y+31,32,ACTION_W*2-44,MIST,false);
    }
    boolean welcome(String headline,String detail,String band,String status,boolean listening){
        if(!begin("w"+headline+detail+band+status+listening+paceKey()+correctionKey()))return false;
        shadow(101,123);
        text("Stillfield Direct",CX,84,78,1080,CREAM,true);
        text(listening?"Mic on   ·   1.64.0":"Mic off   ·   1.64.0",CX,164,34,1000,MIST,false);
        action(CX-ACTION_X,band,status,true);
        rect(CX-ACTION_W,ACTION_Y-ACTION_H,CX+ACTION_W,ACTION_Y+ACTION_H,42,0xf24b281e);
        text("Campfire",CX,ACTION_Y-23,47,384,CREAM,true);
        text("Try a gentle puff",CX,ACTION_Y+31,32,390,0xffffc599,false);
        action(CX+ACTION_X,"Tools","Sound and display",false);
        shadow(757,155);
        if(listening&&paceStep>=0)drawGuide();
        else if(listening)text(headline,CX,642,44,602,CREAM,false);
        else text(headline,CX,690,54,1430,CREAM,false);
        if(listening)drawCorrections();
        text(detail,CX,757,39,1440,WHITE,false);
        text("In Campfire, point at Tools and pinch or press the trigger",CX,827,35,1420,MIST,false);
        return true;
    }
    boolean checkIntro(boolean ready){
        if(!begin("check-intro"+ready))return false;
        rect(100,111,W-100,785,64,0xec091e2c);
        text("S T I L L F I E L D     /     M I C   C H E C K",CX,186,31,1160,MIST,false);
        text("Mouth breathing check",CX,285,79,1196,CREAM,true);
        text("Breathe comfortably through your mouth for one minute.",CX,390,43,1220,WHITE,false);
        text("Six breaths to learn, six to check. No holds.",CX,452,41,1220,WHITE,false);
        text("Your PC can see signal level, direction and scores. No audio.",CX,548,37,1220,MIST,false);
        rect(295,613,W-295,704,46,0xff1e4f58);
        text(ready?"Pinch or tap a trigger to start":"Preparing the mic check…",CX,659,47,901,CREAM,false);
        text("Hold instead to skip",CX,746,34,1196,MIST,false);
        return true;
    }
    boolean checkResult(JSONObject report){
        if(!begin("check-result"+report))return false;
        JSONObject detail=report.optJSONObject("detail");
        boolean saved=report.optBoolean("saved"),interrupted=report.optBoolean("interrupted");
        rect(119,52,W-119,844,67,0xf1091e2c);
        text(interrupted?"Check interrupted":saved?"Personal tuning saved":"Current tuning kept",CX,141,72,1150,CREAM,true);
        if(!interrupted){
            boolean mouth=report.optBoolean("mouth");
            text(mouth?"Mouth breathing   ·   Six later breaths":"How the selected tuning matched your later cues",CX,224,40,1200,MIST,false);
            JSONArray hit=detail.optJSONArray(saved?"hits":"prior");
            JSONArray opposite=detail.optJSONArray(saved?"opposite":"priorOpposite");
            String[] names={"Nose in","Nose out","Mouth in","Mouth out"};
            int[] x={369,671,967,1234};
            String[] labels={"Cue","Matched","Reversed","Unclear"};
            for(int i=0;i<4;i++)text(labels[i],x[i],322,38,245,MIST,false);
            for(int i=mouth?2:0;i<4;i++){
                int y=mouth?434+(i-2)*102:404+i*78;
                if(i%2==0)rect(174,y-36,W-174,y+36,23,0xff163848);
                int yes=hit==null?0:hit.optInt(i),no=opposite==null?0:opposite.optInt(i);
                text(names[i],x[0],y,44,274,WHITE,false);
                text(yes+(mouth?" / 6":" / 3"),x[1],y,44,202,PHASE_COLORS[0],false);
                text(""+no,x[2],y,44,202,no>0?CREAM:WHITE,false);
                text(""+((mouth?6:3)-yes-no),x[3],y,44,202,WHITE,false);
            }
            if(mouth)text("Detected "+report.optInt(saved?"micCount":"priorCount")+" cycles   ·   "+
                (saved?"New mouth profile":detail.optString("reason","Previous settings")),CX,636,38,1190,CREAM,false);
            text("Cue agreement assumes you followed each prompt.",CX,723,36,1175,MIST,false);
        }else{
            text("No changes saved",CX,417,55,1130,WHITE,false);
            text("You can repeat the check in Tools.",CX,507,40,1180,MIST,false);
        }
        text("Pinch or tap a trigger to return to the lake",CX,786,39,1200,CREAM,false);
        return true;
    }
    private boolean handles,checking;
    private int paceStep=-1,paceAlpha;
    private int paceColor;
    void guide(JSONObject cue,boolean tools,boolean check){
        handles=tools;checking=check;
        paceStep=cue==null?-1:Math.max(0,Math.min(60,(int)Math.round(cue.optDouble("progress",0)*60)));
        paceAlpha=cue==null?0:Math.max(0,Math.min(255,(int)Math.round(cue.optDouble("opacity",1)*255)));
        String direction=cue==null?"":cue.optString("direction");
        paceColor="in".equals(direction)?0x91e4ce:"out".equals(direction)?0xffce80:0x9fcfe5;
    }
    private String paceKey(){
        return "g"+handles+checking+paceColor+":"+paceStep+":"+paceAlpha;
    }
    private String correctionKey(){
        return "c"+correctionEnabled+correctionReady+":"+corrected+":"+correctionNote;
    }
    private void drawCorrections(){
        if(!correctionEnabled)return;
        int cy=SessionInput.TARGET_Y,gap=SessionInput.OFFSET,half=SessionInput.HALF_WIDTH,h=SessionInput.HALF_HEIGHT;
        drawCorrection(CX-gap,cy,half,h,"Inhale","in");
        drawCorrection(CX+gap,cy,half,h,"Exhale","out");
    }
    private void drawCorrection(int x,int y,int half,int h,String label,String key){
        boolean hit=key.equals(corrected);
        boolean inhale="in".equals(key);
        if(!correctionReady){
            rect(x-half,y-h,x+half,y+h,33,0xe0122733);
            text(label,x,y-15,39,half*2-24,WHITE,false);
            text("Learning paused",x,y+23,27,half*2-24,MIST,false);return;
        }
        int bg=hit?(inhale?0xf325645e:0xf3764a20):0xdc0c2333;
        int fg=hit?WHITE:PHASE_COLORS[inhale?0:2];
        rect(x-half,y-h,x+half,y+h,36,bg);
        text(label,x,y-15,39,half*2-24,fg,false);
        text(hit&&!correctionNote.isEmpty()?correctionNote:(hit?"Aligned":"Pinch at start"),x,y+23,28,half*2-24,hit?CREAM:MIST,false);
    }
    private void drawPace(boolean numbers){drawPace(numbers,false);}
    private void drawPace(boolean numbers,boolean camp){
        if(handles){
            int x=CX+ACTION_X;
            rect(x-(camp?144:110),camp?354:387,x+(camp?144:110),camp?542:499,38,camp?0xe42c211a:0x990c2634);
            text(checking?"Cancel":"Tools",x,424,38,192,MIST,false);
            text(camp?"Pinch":"Hold",x,camp?484:467,camp?34:29,176,WHITE,false);
        }
        if(numbers)drawGuide();
    }
    private void drawGuide(){
        if(paceStep<0||paceAlpha<8)return;
        float u=paceStep/60f;
        float width=8+280*u;
        int tint=paceColor|(paceAlpha<<24);
        rect(CX-323,594,CX+323,684,44,(paceAlpha*2/3<<24)|0x071927);
        text("Breath sound",CX,626,34,585,WHITE,false);
        rect(CX-288,653,CX+288,664,6,0x52264558);
        rect(CX-width,653,CX+width,664,6,tint);
    }
    // Keep only a short in-memory trace, even while the readout is hidden.
    private final long[] at=new long[120];
    private final int[] beats=new int[at.length],phase=new int[at.length];
    private final int[] phaseMin=new int[at.length],phaseMax=new int[at.length],phaseCount=new int[at.length];
    private final int[] sessionMin=new int[at.length],sessionMax=new int[at.length],sessionCount=new int[at.length];
    private int points;
    private String difference="";
    private boolean fresh;
    private long receivedAt;
    private final PhaseTrend trend=new PhaseTrend();
    void clearTrace(){trend.clear();points=0;fresh=false;difference="";}
    void sample(JSONObject pulse){
        // Hide the previous reading while a new phase awaits its first sample.
        // Keep the trace across that handoff, and break it on a real gap below.
        if(pulse==null){fresh=false;return;}
        long stamp=pulse.optLong("at",-1);
        if(stamp<0 || (points>0&&stamp<=at[points-1]))return;
        if(points>0&&stamp-at[points-1]>=5000){points=0;fresh=false;difference="";}
        int skip=points==at.length?1:0;
        while(skip<points&&stamp-at[skip]>45000)skip++;
        if(skip>0){
            points-=skip;
            System.arraycopy(at,skip,at,0,points);
            System.arraycopy(beats,skip,beats,0,points);
            System.arraycopy(phase,skip,phase,0,points);
            System.arraycopy(phaseMin,skip,phaseMin,0,points);
            System.arraycopy(phaseMax,skip,phaseMax,0,points);
            System.arraycopy(phaseCount,skip,phaseCount,0,points);
            System.arraycopy(sessionMin,skip,sessionMin,0,points);
            System.arraycopy(sessionMax,skip,sessionMax,0,points);
            System.arraycopy(sessionCount,skip,sessionCount,0,points);
        }
        String s=pulse.optString("phase");
        at[points]=stamp;beats[points]=pulse.optInt("bpm");
        phase[points]=phaseIndex(s);
        phaseMin[points]=pulse.optInt("min");phaseMax[points]=pulse.optInt("max");
        phaseCount[points]=pulse.optInt("count");
        sessionMin[points]=pulse.optInt("sessionMin");sessionMax[points]=pulse.optInt("sessionMax");
        sessionCount[points]=pulse.optInt("sessionCount");
        points++;fresh=true;receivedAt=SystemClock.elapsedRealtime();
        difference=pulse.isNull("delta")?"":signed(pulse.optInt("delta"))+" from start";
    }
    private String signed(int value){return value>0?"+"+value:String.valueOf(value);}
    private void trace(){
        int last=points-1,lo=beats[last]-7,hi=beats[last]+7;
        for(int i=0;i<points;i++){lo=Math.min(lo,beats[i]);hi=Math.max(hi,beats[i]);}
        rect(86,19,W-86,169,50,0xdc071b29);
        int color=PHASE_COLORS[phase[last]];
        text(beats[last]+" bpm",242,76,53,249,WHITE,false);
        text(difference.isEmpty()?"LIVE":difference,242,130,29,240,MIST,false);
        text(PHASES[phase[last]]+"   ·   "+phaseCount[last]+" samples",543,63,29,294,color,false);
        text(range(phaseMin[last],phaseMax[last],phaseCount[last]),543,118,45,282,WHITE,false);
        text("Session low – high",867,63,30,301,MIST,false);
        text(range(sessionMin[last],sessionMax[last],sessionCount[last]),867,118,45,292,WHITE,false);
        float px=0,py=0;
        p.setStrokeWidth(5);p.setStrokeCap(Paint.Cap.ROUND);
        for(int i=0;i<points;i++){
            float x=1389-(at[last]-at[i])*313f/45000f;
            float y=142-84f*(beats[i]-lo)/(hi-lo);
            p.setColor(PHASE_COLORS[phase[i]]);
            if(i!=0 && at[i]-at[i-1]<5000)c.drawLine(px,py,x,y,p);
            c.drawCircle(x,y,i==last?8:3,p);
            px=x;py=y;
        }
    }
    private String range(int low,int high,int count){
        if(low<=0||high<=0||count<=0)return "–";
        return low==high?low+" bpm":low+" – "+high;
    }
    boolean live(String top,String sub,String heart,boolean numbers){
        if(!begin((numbers?"l"+top+sub+heart+(fresh?at[points-1]:"")+paceKey():"controls"+handles)+correctionKey()))return false;
        drawPace(numbers);
        if(!numbers){drawCorrections();return true;}
        if(fresh)trace();
        else if(!heart.isEmpty()){
            shadow(88,97);text(heart,CX,87,42,1240,MIST,false);
        }
        shadow(776,118);text(top,CX,741,60,1460,CREAM,false);
        text(sub,CX,818,40,1450,WHITE,false);
        drawCorrections();return true;
    }
    boolean skies(Afterglow sequence,long now){
        int index=sequence.index(now);
        boolean intro=sequence.showName(now);
        if(!begin("skies"+index+":"+intro+":"+sequence.results()))return false;
        if(intro){
            rect(90,750,642,850,40,0x91041524);
            text(Afterglow.NAMES[index],366,799,48,500,CREAM,true);
        }
        int x=Afterglow.X,y=Afterglow.Y,w=Afterglow.HALF_W,h=Afterglow.HALF_H;
        rect(x-w,y-h,x+w,y+h,40,0x85071725);
        text(sequence.results()?"Skip to results":"Back to tools",x,y,34,2*w-32,0xc0e2f2f7,false);
        return true;
    }
    boolean campfireLive(String heart,int round,int count,String stage,float seconds,boolean visible,boolean estimated,boolean emberTide,boolean micLost,String caption){
        int last=points-1;
        boolean connected=heart!=null&&!heart.isEmpty();
        // at[] is on the JS performance clock. Only compare Android receipt
        // time with elapsedRealtime, never mix the two time origins.
        boolean stale=last>=0&&SystemClock.elapsedRealtime()-receivedAt>=5000;
        boolean live=connected&&fresh&&last>=0&&!stale&&beats[last]>0;
        String movement=trend.read(round,stage,live?at[last]:-1,live?beats[last]:0);
        int kind=phaseIndex(stage);
        boolean meter=visible&&kind==0&&paceStep>=0&&paceAlpha>=8;
        String key="hearth-"+caption+"-"+handles+"-"+emberTide+(visible?"-"+round+"-"+count+"-"+stage+"-"+estimated+"-"+micLost+
            (meter?paceKey():"")+"-"+(kind==5?0:(int)seconds)+"-"+connected+"-"+stale+"-"+(live?at[last]:-1):"");
        if(!begin(key))return false;
        // The small upper quad is the only layer at rest. The full texture
        // is also used when the hand comes close to the right-side button.
        drawPace(false,true);
        if(!visible)return true;
        if(!micLost&&!caption.isEmpty()){
            rect(145,179,1391,251,30,0xd0181616);
            text(caption,CX,215,36,1188,0xffffefda,false);
        }
        int sand=0xffe6c6ab, ivory=0xfffff2de, rule=0x44f0d7b8;
        rect(144,17,1392,169,38,0xc71b1717);
        line(186,19,1350,19,2,0x33f0d7b8);
        line(345,49,345,137,2,rule);
        line(593,49,593,137,2,rule);
        line(896,49,896,137,2,rule);
        text("SET",245,57,28,138,sand,false);
        text(String.valueOf(Math.max(1,round)),245,117,54,151,ivory,false);
        text("BREATHS",468,57,28,206,sand,false);
        text(String.valueOf(Math.max(0,count)),468,117,54,196,ivory,false);
        if(meter){
            float w=4+80*paceStep/60f;
            rect(384,149,552,155,3,0x33e6c6ab);
            rect(468-w,149,468+w,155,3,paceColor|(paceAlpha<<24));
        }
        String label=kind==0?"BREATHING":kind==2?"RETURN":kind==3?"QUIET":PHASES[kind].toUpperCase(java.util.Locale.US);
        text(label,744,57,28,330,kind==0?sand:PHASE_COLORS[kind],false);
        String value=kind==5?(estimated?"~Set done":"Set done"):
            ((estimated&&kind>0?"~":"")+formatTimer(seconds));
        text(value,744,117,kind==5?39:54,266,ivory,false);
        if(!live){
            text(micLost?"MICROPHONE":"HEART RATE",1140,57,28,360,sand,false);
            text(micLost?"Offline":!connected?"Off":stale?"Signal stale":"Waiting for pulse",
                1140,114,34,406,0xffd0c7c0,false);
            return true;
        }
        text("BPM",1006,57,28,146,sand,false);
        text(String.valueOf(beats[last]),1006,117,54,180,ivory,false);
        int lo=beats[last]-6,hi=beats[last]+6;
        for(int i=0;i<points;i++){lo=Math.min(lo,beats[i]);hi=Math.max(hi,beats[i]);}
        text(movement.isEmpty()?"LIVE":movement,1230,47,24,272,ivory,false);
        float px=0,py=0;
        for(int i=0;i<points;i++){
            float x=1340-(at[last]-at[i])*220f/45000f;
            float y=119-47f*(beats[i]-lo)/(hi-lo);
            int tint=PHASE_COLORS[phase[i]];
            if(i>0&&at[i]-at[i-1]<5000)line(px,py,x,y,5,tint);
            if(i==last)dot(x,y,7,tint);
            px=x;py=y;
        }
        text("Session  "+range(sessionMin[last],sessionMax[last],sessionCount[last]),1230,143,23,260,MIST,false);
        return true;
    }
    private String formatTimer(float seconds){
        int whole=Math.max(0,(int)seconds);
        return String.format(java.util.Locale.US,"%02d:%02d",whole/60,whole%60);
    }
    boolean menu(String heading,String... labels){
        return choices(heading,"Point with either hand and pinch, or use a controller trigger",labels);
    }
    private int rowY(int row){return rows==4?285+row*153:348+row*182;}
    void campSound(boolean on){
        rect(1085,49,1413,137,33,on?0xff61422b:0xff152f40);
        text(on?"Sound on":"Sound off",1249,93,39,285,CREAM,false);
    }
    static boolean campSoundHit(float x,float y){
        return Math.abs(CX+x*W/5.5f-1249)<=164 && Math.abs(H*.5f-y*W/5.5f-93)<=44;
    }
    boolean choices(String heading,String hint,String... labels){
        if(!begin("m"+heading+hint+Arrays.toString(labels)))return false;
        rect(53,26,W-53,H-26,65,0xe6071b29);
        rows=labels.length/2;
        text(heading,CX,rows==4?95:124,rows==4?62:70,1260,CREAM,true);
        text(hint,CX,rows==4?170:214,39,1320,MIST,false);
        for(int i=0;i<labels.length;i++){
            if(labels[i].isEmpty())continue;
            int x=CX+((i%2==0)?-337:337), y=rowY(i/2), h=rows==4?65:74;
            rect(x-313,y-h,x+313,y+h,42,i==0?0xff285463:0xff152f40);
            text(labels[i],x,y,rows==4?44:48,561,i==0?CREAM:WHITE,false);
        }
        return true;
    }
    int hit(float x,float y){
        float px=CX+x*W/5.5f,py=H*.5f-y*W/5.5f;
        for(int i=0;i<rows*2;i++){
            if(Math.abs(px-(CX+((i%2==0)?-337:337)))<=318&&Math.abs(py-rowY(i/2))<=(rows==4?69:79))return i;
        }
        return -1;
    }
    boolean heartHistory(JSONArray entries,String clock){
        if(!begin("hr"+clock+entries))return false;
        rect(53,26,W-53,H-26,65,0xe6071b29);
        text("Heart rate by phase",CX,94,62,1320,CREAM,true);
        text("Observed range    ·    median    ·    readings    ·    change from start    ·    "+clock,CX,162,32,1360,MIST,false);
        text("Set   /   Start",291,232,36,355,WHITE,false);
        for(int j=0;j<3;j++)text(j==2?"Return":PHASES[j],641+j*298,232,38,274,PHASE_COLORS[j],false);
        if(entries.length()==0){
            text("Connect a heart sensor before a session",CX,423,48,1320,WHITE,false);
            text("Only sets with heart readings appear here",CX,504,39,1250,MIST,false);
        }
        String[] keys={"breathing","serene","return"};
        for(int i=0;i<Math.min(entries.length(),5);i++){
            JSONObject row=entries.optJSONObject(i);if(row==null)continue;
            int y=312+97*i;
            rect(94,y-41,W-94,y+45,21,0x85142e40);
            String label=(row.optBoolean("paused")?"Paused ":"Set ")+row.optInt("round");
            text(label+"   /   "+(row.isNull("baseline")?"–":row.optInt("baseline")+" bpm"),291,y-13,35,361,WHITE,false);
            text(row.optString("time"),291,y+22,27,370,MIST,false);
            for(int j=0;j<3;j++){
                int x=641+j*298;JSONObject h=row.optJSONObject(keys[j]);
                if(h==null){text("–",x,y,41,230,MIST,false);continue;}
                int count=h.optInt("count");
                String delta=h.isNull("delta")?"":"  ("+signed(h.optInt("delta"))+")";
                String range=count==1?h.optInt("min")+" bpm":h.optInt("min")+"–"+h.optInt("max")+" bpm";
                text(range,x,y-14,35,265,PHASE_COLORS[j],false);
                text("median "+h.optInt("median")+" · "+count+(count==1?" reading":" readings")+delta,
                    x,y+22,23,282,MIST,false);
            }
        }
        text("Pinch or trigger to go back",CX,807,36,1250,MIST,false);
        return true;
    }
    boolean history(String[] entries,String clock){
        if(!begin("h"+clock+Arrays.toString(entries)))return false;
        rect(53,26,W-53,H-26,65,0xe6071b29);
        text("Recent sets",CX,103,64,1314,CREAM,true);
        text(clock+"    ·    Set    ·    Breaths    ·    Quiet / Return",CX,179,36,1360,MIST,false);
        if(entries.length==0)text("Your sessions on Direct will appear here",CX,411,48,1300,WHITE,false);
        for(int i=0;i<Math.min(5,entries.length);i++)
            text(entries[i],CX,252+i*101,43,1310,WHITE,false);
        text("Pinch or trigger to go back",CX,789,40,1280,MIST,false);
        return true;
    }
}
