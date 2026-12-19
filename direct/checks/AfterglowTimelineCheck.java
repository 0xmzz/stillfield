package dev.stillfield.direct;

/** Run with java -ea. No device input, audio output, or timed sleeps. */
public final class AfterglowTimelineCheck {
    public static void main(String[] args) {
        Afterglow s = new Afterglow();
        assert Afterglow.clip(0)==-1 && Afterglow.clip(-1)==-1;
        for(int i=1;i<=16;i++)assert Afterglow.clip(i)==(i-1)%4;
        assert !s.running();
        assert !s.exit("hold",0,0,1000);
        long start = 56789876;
        s.start(start,true);
        assert s.results() && s.running();
        assert s.elapsed(start - 100) == 0;
        int[] starts = {0, 12000, 32000, 52000, 72000};
        String[] scenes={"First Breath","Dissolution","Transcendence","Revelation"};
        for (int i=0;i<4;i++) {
            long now=start+starts[i], end=start+starts[i+1];
            assert scenes[i].equals(Afterglow.NAMES[s.index(now)]);
            assert s.index(now)==i && s.showName(now+2999);
            assert !s.showName(now+3000) && !s.finished(end-1);
            assert s.index(end-1)==i;
            assert s.nextTick(now)==3000;
            assert s.nextTick(now+3000)==end-now-3000;
            assert s.nextTick(end-1)==1;
            assert s.exit("hold",0,0,now+1200);
            assert s.exit("pinch",1.80f,-1.26f,now+1200);
        }
        assert !s.finished(start+60000) && s.finished(start+72000);
        assert !s.showName(start+72001) && s.nextTick(start+72001)==0;
        assert !s.exit("hold",0,0,start+398);
        assert !s.exit("tap",0,0,start+500);
        assert s.exit("tap",1.80f,-1.26f,start+500);
        assert s.exit("pinch",1.80f,-1.26f,start+500);
        assert s.exit("hold",0,0,start+500);
        s.stop();
        assert !s.running();
        s.start(start+80000,false);
        assert !s.results() && s.index(start+80000)==0;
        s=new Afterglow(false);
        s.start(start,false);
        assert s.introDuration()==0 && s.index(start)==1;
        assert !s.exit("hold",0,0,start+398) && s.exit("hold",0,0,start+500);
        assert s.index(start+20000)==2 && s.index(start+40000)==3;
        assert s.nextTick(start)==3000 && s.nextTick(start+59999)==1;
        assert !s.finished(start+59999) && s.finished(start+60000);
        System.out.println("First Breath + Three Skies timing, labels, skip and preview passed");
    }
}
