package dev.stillfield.direct;

import java.util.Locale;
import org.json.*;

// One time axis for the whole session. Only the detail panel follows selection.
// Coordinates and hit boxes use the same metre-to-pixel transform as SessionInput.
final class SessionChart {
    static final int DONE=-2;
    private static final int WHITE=0xffeff8fa,MIST=0xffbbd6df,MINT=0xff91e4ce,
        BLUE=0xff8dcaff,GOLD=0xffffce80,CORAL=0xffff9e88,GRID=0x505c92a5;
    private static final int[] COL={MINT,BLUE,GOLD,CORAL,0xffffebad,0xffc7b9ef};
    private static final String[] PHASE={"Breathing","Serene","Inhale","Full hold","Release","Rest"};
    private static final String[] FIELD={"breathing","serene","returnInhale","finalHold","release","rest"};
    private static final int L=172,R=1396,TOP=194,BOTTOM=420,STEP=278;
    private static final int PLOT=0,TABLE=1,TREND=2;
    private JSONObject data;
    private JSONArray sets=new JSONArray(),points=new JSONArray(),trends=new JSONArray();
    private int selected,mode,revision,index,total,lo,hi;
    private double end;
    void loading(){data=null;revision++;}
    private static JSONArray rows(JSONObject o,String k){
        JSONArray a=o.optJSONArray(k);return a==null?new JSONArray():a;
    }
    void show(JSONObject report){
        data=report;revision++;mode=PLOT;
        sets=rows(report,"sets");points=rows(report,"points");trends=rows(report,"trends");
        index=report.optInt("index");total=report.optInt("total");selected=Math.max(0,sets.length()-1);
        end=Math.max(1,report.optDouble("seconds",0));
    }
    private static String clock(double v){
        int n=(int)Math.round(v);
        return String.format(Locale.US,"%d:%02d",n/60,n%60);
    }
    private static String sec(JSONObject n,String k){
        if(n==null||n.isNull(k))return "–";
        double s=n.optDouble(k,0);
        return s<60?String.format(Locale.US,"%.1f s",s):clock(s);
    }
    private static String range(JSONObject n){
        if(n==null||n.optInt("min")<=0)return "–";
        return n.optInt("min")==n.optInt("max")?""+n.optInt("min"):n.optInt("min")+"–"+n.optInt("max");
    }
    private static void button(Hud h,int x,int y,int w,String label,boolean enabled,boolean on){
        h.rect(x-w/2f,y-43,x+w/2f,y+43,29,on?0xff94e2cf:enabled?0xff214556:0xff142e3d);
        h.text(label,x,y,35,w-24,on?0xff0a2b36:enabled?WHITE:0xff78919a,false);
    }
    private void legend(Hud h){
        for(int i=0;i<PHASE.length;i++){
            int x=252+i*211;
            h.dot(x-94,143,7,COL[i]);h.text(PHASE[i],x,143,28,162,COL[i],false);
        }
    }
    private void axes(Hud h,int min,int max,int top,int bottom){
        lo=(min-1)/5*5;hi=(max+5)/5*5;
        if(hi-lo<10)hi=lo+10;
        for(int i=0;i<3;i++){
            int val=lo+(hi-lo)*i/2;
            float y=height(val,top,bottom);
            h.line(L,y,R,y,2,GRID);
            h.text(""+val,111,Math.round(y),29,83,MIST,false);
        }
    }
    private float height(int val,int top,int bottom){return bottom-(val-lo)*(bottom-top)/(float)(hi-lo);}
    private float x(JSONArray p){return L+(R-L)*(float)(p.optDouble(0,0)/end);}
    private void plot(Hud h,JSONObject s){
        legend(h);
        if(points.length()==0){
            h.rect(104,201,1432,440,36,0x66224a58);
            boolean stats=false;
            for(int i=0;i<sets.length();i++)if(sets.optJSONObject(i).optJSONObject("range")!=null)stats=true;
            h.text(stats?"Set summaries only":"No heart rate recorded",768,286,50,1230,WHITE,true);
            h.text(stats?"Open By phase for the heart rates saved with this session.":"Breath timing is available without a sensor.",768,367,34,1230,MIST,false);
            return;
        }
        int min=250,max=0;
        for(int i=0;i<points.length();i++){
            int bpm=points.optJSONArray(i).optInt(1);
            min=Math.min(min,bpm);max=Math.max(max,bpm);
        }
        axes(h,min,max,TOP,BOTTOM);
        // Shade the selected set without drawing a line across missing data.
        JSONArray prev=null;
        float px=0,py=0;
        for(int i=0;i<points.length();i++){
            JSONArray p=points.optJSONArray(i);
            float nx=x(p),ny=height(p.optInt(1),TOP,BOTTOM);
            int kind=p.optInt(3),round=p.optInt(2),c=COL[kind];
            if(prev==null||prev.optInt(2)!=round){
                int j=i;
                while(j+1<points.length()&&points.optJSONArray(j+1).optInt(2)==round)j++;
                float right=j+1<points.length()?x(points.optJSONArray(j+1)):x(points.optJSONArray(j));
                if(round==s.optInt("round"))h.rect(nx,TOP-6,Math.max(nx+3,right),BOTTOM+5,5,0x1e99efd8);
                h.line(nx,TOP-6,nx,BOTTOM+5,2,0x80548596);
                if(right-nx>=96)h.text("S"+round,Math.round(nx)+40,TOP+19,24,65,MIST,false);
            }
            if(prev!=null&&p.optInt(4)==0){
                float mx=(px+nx)/2,my=(py+ny)/2;
                h.line(px,py,mx,my,5,COL[prev.optInt(3)]);h.line(mx,my,nx,ny,5,c);
            }
            h.dot(nx,ny,kind==3?4.7f:3.2f,c);prev=p;px=nx;py=ny;
        }
        for(int i=0;i<=4;i++)h.text(clock(i*end/4),L+(R-L)*i/4,454,29,150,MIST,false);
    }
    private void setDetail(Hud h,JSONObject s){
        JSONObject r=s.optJSONObject("range"),b=s.optJSONObject("breath"),bands=data.optJSONObject("bands");
        button(h,226,532,268,"Earlier set",selected>0,false);
        button(h,1310,532,268,"Later set",selected+1<sets.length(),false);
        String label="Set "+s.optInt("round")+" of "+sets.length();
        if(b!=null)label+="   ·   ~"+b.optInt("breaths")+" breaths";
        if(r!=null&&!r.isNull("seconds"))label+="   ·   "+sec(r,"seconds")+" tracked";
        h.text(label,768,532,36,786,WHITE,false);
        String[] names={"Range · bpm",bands==null?"Low band":"≤ "+bands.optInt("low")+" bpm",
            bands==null?"High band":"≥ "+bands.optInt("high")+" bpm","Final hold · bpm"};
        String[] vals={range(r),sec(r,"lowSeconds"),sec(r,"highSeconds"),range(s.optJSONObject("finalHold"))};
        for(int i=0;i<4;i++){
            int x=264+i*336;
            h.text(names[i],x,607,30,315,MIST,false);h.text(vals[i],x,656,45,315,COL[i],false);
        }
        String notes=b==null?"No breath timing saved for this set":
            "In "+sec(b,"in")+"    ·    Out "+sec(b,"out")+"    ·    Quiet "+sec(b,"quiet")+
            "    ·    Final hold "+sec(b,"returnQuiet")+(b.isNull("signalPercent")?"":"    ·    Mic "+b.optInt("signalPercent")+"%");
        h.text(notes,768,721,32,1320,MIST,false);
    }
    private void table(Hud h,JSONObject current){
        boolean legacy=current.optJSONObject("return")!=null&&current.optJSONObject("returnInhale")==null&&current.optJSONObject("finalHold")==null;
        String[] col={"Phase","Range · bpm","Median · bpm","HR tracked"};
        int[] cx={258,617,959,1280};
        for(int i=0;i<4;i++)h.text(col[i],cx[i],146,31,297,MIST,false);
        for(int j=0;j<FIELD.length;j++){
            JSONObject p=current.optJSONObject(legacy&&j==2?"return":FIELD[j]);
            int y=199+j*49;
            h.rect(80,y-22,1456,y+22,12,(j%2==0?0xff163846:0xff102f3d));
            h.text(legacy&&j==2?"Return · all":PHASE[j],cx[0],y,30,327,COL[j],false);
            h.text(range(p),cx[1],y,36,276,WHITE,false);
            h.text(p==null||p.isNull("median")?"–":""+p.optInt("median"),cx[2],y,36,276,WHITE,false);
            h.text(sec(p,"seconds"),cx[3],y,36,276,WHITE,false);
        }
    }
    private float trendX(int i){return L+(i+.5f)*(R-L)/trends.length();}
    private void trend(Hud h){
        h.text("Session low",354,150,34,320,BLUE,false);
        h.text("Session high",768,150,34,320,GOLD,false);
        h.text("Final hold peak",1182,150,34,335,CORAL,false);
        int min=250,max=0;
        for(int i=0;i<trends.length();i++){
            JSONObject row=trends.optJSONObject(i);
            min=Math.min(min,row.optInt("min"));max=Math.max(max,row.optInt("max"));
        }
        int top=232,bottom=546,n=trends.length();
        axes(h,min,max,top,bottom);
        for(int i=0;i<n;i++){
            JSONObject row=trends.optJSONObject(i);
            float x=trendX(i),low=height(row.optInt("min"),top,bottom),high=height(row.optInt("max"),top,bottom);
            if(row.optInt("index")==index)h.rect(x-48,top-46,x+48,bottom+49,25,0x2491e4ce);
            h.line(x,low,x,high,9,0xff466879);
            h.dot(x,low,10,BLUE);h.dot(x,high,10,GOLD);
            h.text(""+row.optInt("max"),Math.round(x),Math.round(high)-29,28,92,GOLD,false);
            h.text(""+row.optInt("min"),Math.round(x),Math.round(low)+30,28,92,BLUE,false);
            if(!row.isNull("hold"))h.dot(x+15,height(row.optInt("hold"),top,bottom),9,CORAL);
            String day=row.optString("time").split(",")[0];
            h.text(day,Math.round(x),621,28,(R-L)/n-5,MIST,false);
        }
        h.text("Latest "+n+" completed "+(n==1?"session":"sessions")+" with heart rate   ·   Tap a column to open",768,709,33,1300,WHITE,false);
    }
    boolean draw(Hud h){
        if(!h.begin("review-"+revision))return false;
        h.rect(38,20,1498,876,62,0xf9092230);
        h.text(mode==TREND?"Heart rate over time":mode==TABLE?"Heart rate by phase":"Session heart rate",478,80,54,819,WHITE,true);
        if(data==null||total==0||sets.length()==0){
            h.text(data==null?"Loading…":"No sessions yet",768,395,56,1200,WHITE,true);
            if(data!=null)h.text("Finish a breathing session to see your chart here.",768,480,34,1180,MIST,false);
            button(h,768,808,267,"Done",true,true);return true;
        }
        h.text(mode==TREND?"Beats per minute":data.optString("time")+(data.optBoolean("paused")?"   ·   Partial":"")+
            "    ·    "+(index+1)+" / "+total,1172,81,31,545,MIST,false);
        if(mode==TREND)trend(h);
        else{
            JSONObject s=sets.optJSONObject(selected);
            if(mode==TABLE)table(h,s);else plot(h,s);
            setDetail(h,s);
        }
        button(h,768-2*STEP,808,257,"Done",true,true);
        button(h,768-STEP,808,257,"Older",index+1<total,false);
        button(h,768,808,257,"Newer",index>0,false);
        button(h,768+STEP,808,257,mode==TABLE?"Chart":"By phase",true,false);
        button(h,768+2*STEP,808,257,mode==TREND?"Chart":"Trends",trends.length()>0,false);
        return true;
    }
    int tap(float x,float y){
        float px=768+x*1536f/5.5f,py=448-y*1536f/5.5f;
        boolean footer=Math.abs(py-808)<=46;
        if(data==null||total==0||sets.length()==0)return footer&&Math.abs(px-768)<=134?DONE:-1;
        if(footer){
            int k=Math.round((px-768)/STEP);
            if(Math.abs(px-768-k*STEP)>131)return -1;
            if(k==-2)return DONE;
            if(k==-1&&index+1<total)return index+1;
            if(k==0&&index>0)return index-1;
            if(k==1)mode=mode==TABLE?PLOT:TABLE;
            if(k==2&&trends.length()>0)mode=mode==TREND?PLOT:TREND;
        }else if(mode==TREND){
            if(px>=L&&px<R&&py>=185&&py<=648)
                return trends.optJSONObject((int)((px-L)*trends.length()/(R-L))).optInt("index");
        }else if(Math.abs(py-532)<=46){
            if(Math.abs(px-226)<=134&&selected>0)selected--;
            if(Math.abs(px-1310)<=134&&selected+1<sets.length())selected++;
        }else if(mode==PLOT&&py>=TOP-16&&py<=BOTTOM+15&&px>=L-16&&px<=R+16){
            float best=Float.MAX_VALUE;int round=-1;
            for(int i=0;i<points.length();i++){
                JSONArray p=points.optJSONArray(i);
                float diff=Math.abs(px-x(p));if(diff<best){best=diff;round=p.optInt(2);}
            }
            for(int i=0;i<sets.length();i++)if(sets.optJSONObject(i).optInt("round")==round)selected=i;
        }
        revision++;return -1;
    }
}
