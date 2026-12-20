package dev.stillfield.direct;

// Independent of the rolling graph. A gap cannot become a phase baseline.
final class PhaseTrend {
    private int round, first;
    private String phase="";
    private long start=-1,last=-1;
    private boolean gap;
    void clear(){ round=0;phase="";start=last=-1;gap=false; }
    String read(int set,String part,long at,int bpm){
        if(set!=round||!phase.equals(part)){
            clear();round=set;phase=part==null?"":part;
        }
        if(at<0||bpm<=0)return "";
        if(start<0){start=at;first=bpm;}
        if(last>=0&&at-last>=5000)gap=true;
        last=at;
        if(gap||at-start<2000)return "";
        int d=bpm-first;
        return (d>0?"+":"")+d+" since phase start";
    }
}
