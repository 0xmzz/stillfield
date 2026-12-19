package dev.stillfield.direct;

import java.io.PrintWriter;
import java.util.ArrayList;

/** In-memory, single-set USB diagnostics. The producer never waits for USB.
 *  Native monotonic timestamps are reduced to offsets before leaving the app.
 *  State is collected only after the dedicated Activity.dump command arms it. */
final class FireTrace {
    private static final int LIMIT=19500, CHUNK=320;
    private final ArrayList<String> entries=new ArrayList<>();
    private String state="idle";
    private long epoch,ending;
    private int firstRound;
    private boolean mark;
    private volatile long[] buffer;
    private int generation;

    synchronized int arm(){
        if(buffer==null){
            entries.clear();epoch=ending=0;firstRound=0;mark=false;
            state="armed";buffer=new long[8];generation++;
        }
        return generation;
    }
    long[] buffer(){return buffer;}
    synchronized void mark(){if(buffer!=null)mark=true;}
    synchronized boolean finish(String end){
        if(buffer==null)return false;
        buffer=null;state=end;return true;
    }
    synchronized int token(){return generation;}
    synchronized void clear(){
        buffer=null;state="idle";entries.clear();mark=false;generation++;
    }
    synchronized boolean add(long[] clocks,int round,String row){
        if(buffer==null||clocks!=buffer||clocks[0]==0)return false;
        long now=clocks[0];
        if(epoch==0){epoch=now;firstRound=round;state="sampling";}
        if(round>firstRound && ending==0)ending=now+1200000L;
        long rt=clocks[1]<epoch?-1:clocks[1]-epoch;
        entries.add("["+(now-epoch)+","+rt+","+clocks[2]+","+clocks[3]+","+clocks[4]+","+mark+","+row+
            ",["+clocks[5]+","+clocks[6]+","+clocks[7]+"]]");
        mark=false;
        return entries.size()>=LIMIT || (ending!=0&&now>=ending);
    }
    void dump(PrintWriter out,int from){
        String header;
        String[] batch;
        synchronized(this){
            int start=Math.max(0,Math.min(from,entries.size()));
            int end=Math.min(start+CHUNK,entries.size());
            batch=entries.subList(start,end).toArray(new String[0]);
            header="STILLFIELD_FIRE "+state+" "+generation+" "+start+" "+end+" "+entries.size();
        }
        out.println(header);
        for(String row:batch)out.println("SF_ROW "+row);
    }
}
