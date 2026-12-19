package dev.stillfield.direct;

import java.io.PrintWriter;
import java.io.StringWriter;

/** Test the single-set capture without a mic or a running headset. */
public final class FireTraceCheck {
    private static String dump(FireTrace trace,int from){
        StringWriter w=new StringWriter();
        trace.dump(new PrintWriter(w),from);
        return w.toString();
    }
    public static void main(String[] args) {
        FireTrace trace=new FireTrace();
        assert trace.buffer()==null;
        trace.arm();
        long[] samples=trace.buffer();
        for(int i=0;i<420;i++){
            samples[0]=1000000+16000*i;samples[1]=samples[0]-4500;
            if(i==321)trace.mark();
            boolean finish=trace.add(samples,i>=340?2:1,"[]");
            assert finish==(i>=415);
        }
        assert dump(trace,0).startsWith("STILLFIELD_FIRE sampling 1 0 320 420");
        String tail=dump(trace,320);
        assert tail.contains("SF_ROW [5136000,5131500,0,0,0,true,[],[0,0,0]]");
        assert tail.indexOf("true")==tail.lastIndexOf("true");
        trace.finish("complete");
        assert !trace.add(samples,2,"[]");
        assert dump(trace,420).startsWith("STILLFIELD_FIRE complete 1 420 420 420");
        trace.clear();
        assert !dump(trace,0).contains("SF_ROW");
        trace.arm();
        assert !trace.add(samples,1,"[]");
        assert dump(trace,0).startsWith("STILLFIELD_FIRE armed 3 0 0 0");
        System.out.println("PASS trace timing, paging, optional mark, expiry and reset");
    }
}
