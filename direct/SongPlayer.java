package dev.stillfield.direct;

import android.content.Context;
import android.media.*;
import android.os.SystemClock;
import android.util.Log;
import java.io.InputStream;

// A single foreground track owns both phases. Repeated requests keep the
// stream alive without retriggering the fade or resetting oscillator phases.
final class SongPlayer implements Runnable {
    private static final String TAG="StillfieldSong";
    private final Context appContext;
    private final AudioManager manager;
    private volatile boolean closed,failed,allowed,headphones,reflectionWanted;
    private volatile int wanted,advancing;
    private volatile long lastRequest,lastProgress;
    private volatile float responseEnergy,responseRate,responseDepth,responseBloom;
    private volatile long lastResponse;
    private volatile boolean campEnabled;
    private volatile float campWind,campHeat,campCatch,campDusk,campPan;
    private volatile String campStage="breathing";
    private volatile long lastCamp;
    private volatile boolean surfEnabled;
    private volatile long lastSurf;
    private final Object wake=new Object();

    SongPlayer(Context context){
        appContext=context.getApplicationContext();
        manager=appContext.getSystemService(AudioManager.class);
        new Thread(this,"Stillfield deep waves").start();
    }
    void select(boolean phones){headphones=phones;}
    void allow(boolean value){
        allowed=value;
        if(!value){wanted=0;advancing=0;responseEnergy=responseRate=responseDepth=responseBloom=0;lastResponse=0;
            campEnabled=false;campWind=campHeat=campCatch=campDusk=campPan=0;campStage="breathing";lastCamp=0;
            surfEnabled=false;lastSurf=0;}
        synchronized(wake){wake.notifyAll();}
    }
    /** Update the live breath layer. The UI sends zeros when input is absent. */
    void response(float energy,float rate,float depth,float bloom){
        if(closed||!allowed||reflectionWanted)return;
        long stamp=SystemClock.elapsedRealtime();
        boolean rising=(stamp-lastResponse>=180||(responseEnergy<.0005f&&responseBloom<.0005f))
                &&(energy>=.0005f||bloom>=.0005f);
        responseEnergy=bound(energy);responseRate=bound(rate);responseDepth=bound(depth);responseBloom=bound(bloom);
        lastResponse=stamp;
        if(rising)synchronized(wake){wake.notifyAll();}
    }
    private static float bound(float value){return Float.isFinite(value)?Math.max(0,Math.min(1,value)):0;}
    /** Update the optional campfire layer. Input is ignored while reflection runs. */
    void camp(boolean enabled,float wind,float heat,float catchLight){
        camp(enabled,wind,heat,catchLight,0,0);
    }
    void camp(boolean enabled,float wind,float heat,float catchLight,float dusk,float pan){
        camp(enabled,wind,heat,catchLight,dusk,pan,"breathing");
    }
    /** Update Campfire's continuous phase treatment without restarting audio. */
    void camp(boolean enabled,float wind,float heat,float catchLight,float dusk,float pan,String stage){
        if(closed||!allowed||reflectionWanted)return;
        if(!enabled&&!campEnabled)return;
        boolean rising=enabled&&(!campEnabled||SystemClock.elapsedRealtime()-lastCamp>=250);
        campEnabled=enabled;campWind=bound(wind);campHeat=bound(heat);campCatch=bound(catchLight);
        campDusk=bound(dusk);campPan=Math.max(-1,Math.min(1,Float.isFinite(pan)?pan:0));
        campStage=stage==null?"breathing":stage;
        lastCamp=SystemClock.elapsedRealtime();
        if(rising)synchronized(wake){wake.notifyAll();}
    }
    /** Keep real shoreline ambience tied to the visible Campfire scene. */
    void surf(boolean enabled){
        if(closed||!allowed)return;
        long stamp=SystemClock.elapsedRealtime();
        boolean notify=enabled!=surfEnabled||(enabled&&stamp-lastSurf>=900);
        surfEnabled=enabled;lastSurf=stamp;
        if(notify)synchronized(wake){wake.notifyAll();}
    }
    /** Start or cancel the one-minute post-session integration score. */
    void reflection(boolean value){
        if(closed)return;
        reflectionWanted=value;
        synchronized(wake){wake.notifyAll();}
    }
    void close(){reflectionWanted=false;closed=true;allow(false);}

    // 0 awaiting playback, 1/2 advancing, -1 Web Audio fallback, -2 device mute.
    int request(int cue){
        if(!allowed||closed||cue<0||cue>2){wanted=0;return -1;}
        if(failed)return -1;
        long now=SystemClock.elapsedRealtime();
        lastRequest=now;
        if(cue!=wanted){
            advancing=0;wanted=cue;
            synchronized(wake){wake.notifyAll();}
        }
        if(cue==0)return 0;
        if(manager!=null && (manager.isStreamMute(AudioManager.STREAM_MUSIC) ||
                manager.getStreamVolume(AudioManager.STREAM_MUSIC)==0))return -2;
        return now-lastProgress<500?advancing:0;
    }
    private static AudioTrack createTrack(int bytes){
        int minimum=AudioTrack.getMinBufferSize(WaveMixer.RATE,AudioFormat.CHANNEL_OUT_STEREO,
            AudioFormat.ENCODING_PCM_16BIT);
        return new AudioTrack.Builder().setAudioAttributes(new AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
            .setAudioFormat(new AudioFormat.Builder().setSampleRate(WaveMixer.RATE)
                .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                .setEncoding(AudioFormat.ENCODING_PCM_16BIT).build())
            .setTransferMode(AudioTrack.MODE_STREAM).setBufferSizeInBytes(Math.max(minimum,bytes)).build();
    }
    @Override public void run(){
        AudioTrack track=null;
        try{
            short[] chunk=new short[960]; // 20 ms, interleaved stereo
            WaveMixer mixer=new WaveMixer(headphones);
            loadFireBeds(mixer);
            loadSurf(mixer);
            AfterglowScore afterglow=new AfterglowScore();
            boolean playing=false;
            boolean reflectionPlaying=false;
            int previous=-1,head=0;
            long submittedFrames=0;
            long progress=0;
            Log.i(TAG,"Deep Waves ready at 24 kHz");
            while(!closed){
                long now=SystemClock.elapsedRealtime();
                int cue=allowed && now-lastRequest<1100?wanted:0;
                boolean responseFresh=allowed && lastResponse!=0 && now-lastResponse<180;
                mixer.response(responseFresh?responseEnergy:0,responseFresh?responseRate:0,
                        responseFresh?responseDepth:0,responseFresh?responseBloom:0);
                boolean campFresh=allowed && lastCamp!=0 && now-lastCamp<300;
                mixer.camp(campFresh&&campEnabled,campFresh?campWind:0,campFresh?campHeat:0,campFresh?campCatch:0,
                        campFresh?campDusk:0,campFresh?campPan:0,campFresh?campStage:"breathing");
                boolean surfFresh=allowed && surfEnabled && lastSurf!=0 && now-lastSurf<900;
                mixer.surf(surfFresh);
                if(reflectionWanted){
                    if(manager!=null && (manager.isStreamMute(AudioManager.STREAM_MUSIC) ||
                            manager.getStreamVolume(AudioManager.STREAM_MUSIC)==0)){
                        reflectionWanted=false;
                        continue;
                    }
                    if(playing){
                        track.pause();track.flush();mixer.reset();
                        playing=false;advancing=0;
                    }
                    if(track==null){
                        track=createTrack(chunk.length*4);
                        if(track.getState()!=AudioTrack.STATE_INITIALIZED)
                            throw new IllegalStateException("No media output");
                    }
                    if(!reflectionPlaying){
                        afterglow.start();reflectionPlaying=true;
                        track.play();head=track.getPlaybackHeadPosition();progress=now;
                    }
                    afterglow.render(chunk);
                    int done=0;
                    while(done<chunk.length&&!closed&&reflectionWanted){
                        int wrote=track.write(chunk,done,chunk.length-done,AudioTrack.WRITE_NON_BLOCKING);
                        if(wrote<0)throw new IllegalStateException("Reflection output error "+wrote);
                        if(wrote==0){
                            if(SystemClock.elapsedRealtime()-progress>800)
                                throw new IllegalStateException("Reflection playback stalled");
                            Thread.sleep(5);
                        }
                        done+=wrote;
                    }
                    // Track playback progress throughout this separate stream.
                    // Otherwise the first busy audio buffer after 800 ms
                    // looks like a stall even when the device is playing.
                    int nowPlaying=track.getPlaybackHeadPosition();
                    if(nowPlaying!=head){
                        head=nowPlaying;progress=SystemClock.elapsedRealtime();
                    }
                    if(afterglow.done()||!reflectionWanted){
                        afterglow.stop();reflectionPlaying=false;reflectionWanted=false;
                        track.pause();track.flush();
                    }
                    continue;
                }
                if(reflectionPlaying){
                    afterglow.stop();reflectionPlaying=false;
                    track.pause();track.flush();playing=false;
                }
                if(!allowed || (cue==0 && mixer.idle())){
                    if(playing){
                        track.pause();track.flush();mixer.reset();
                        playing=false;advancing=0;
                    }
                    synchronized(wake){
                        long stamp=SystemClock.elapsedRealtime();
                        boolean freshTone=(responseEnergy>=.0005f||responseBloom>=.0005f)&&stamp-lastResponse<180;
                        boolean freshCamp=campEnabled&&stamp-lastCamp<300;
                        boolean freshSurf=surfEnabled&&stamp-lastSurf<900;
                        if(!closed&&!reflectionWanted&&(!allowed||(!freshTone&&!freshCamp&&!freshSurf&&(wanted==0||stamp-lastRequest>=1100))))
                            wake.wait(500);
                    }
                    continue;
                }
                if(track==null){
                    track=createTrack(chunk.length*4);
                    if(track.getState()!=AudioTrack.STATE_INITIALIZED)
                        throw new IllegalStateException("No media output");
                }
                if(!playing){track.play();playing=true;previous=-1;submittedFrames=Integer.toUnsignedLong(track.getPlaybackHeadPosition());}
                if(previous!=cue){
                    previous=cue;advancing=0;head=track.getPlaybackHeadPosition();progress=now;
                }
                mixer.setHeadphones(headphones);
                long queued=(submittedFrames-Integer.toUnsignedLong(track.getPlaybackHeadPosition()))&0xffffffffL;
                mixer.presentAt(System.nanoTime(),queued>WaveMixer.RATE?0:(int)queued);
                mixer.render(cue,chunk);
                int done=0;
                while(done<chunk.length&&!closed&&allowed){
                    int wrote=track.write(chunk,done,chunk.length-done,AudioTrack.WRITE_NON_BLOCKING);
                    if(wrote<0)throw new IllegalStateException("Media output error "+wrote);
                    if(wrote==0){
                        if(SystemClock.elapsedRealtime()-progress>800)throw new IllegalStateException("Media output stalled");
                        Thread.sleep(5);
                    }
                    done+=wrote;
                }
                submittedFrames+=done/2;
                int position=track.getPlaybackHeadPosition();
                if(position!=head){
                    progress=SystemClock.elapsedRealtime();head=position;
                    if(cue==wanted&&cue!=0&&allowed){
                        if(advancing!=cue)Log.i(TAG,"Wave playback moving · "+cue+(headphones?" · headphones":" · speakers"));
                        lastProgress=progress;advancing=cue;
                    }
                }else if(SystemClock.elapsedRealtime()-progress>800)throw new IllegalStateException("Playback stalled");
            }
        }catch(Exception e){
            failed=true;Log.w(TAG,"Native wave player unavailable",e);
        }finally{
            reflectionWanted=false;
            advancing=0;
            if(track!=null){try{track.pause();track.flush();}catch(Exception ignored){}track.release();}
        }
    }

    private void loadFireBeds(WaveMixer mixer){
        try{
            mixer.setFireSamples(readFire("fire1.pcm"),readFire("fire2.pcm"));
            Log.i(TAG,"Campfire recordings loaded");
        }catch(Exception e){
            Log.w(TAG,"Campfire recordings unavailable; using synthesized bed",e);
        }
    }
    private void loadSurf(WaveMixer mixer){
        try{
            mixer.setSurfSamples(readFire("surf154.pcm"));
            Log.i(TAG,"Real shore surf loaded");
        }catch(Exception e){
            Log.w(TAG,"Shore surf unavailable; using fire and synthesized ambience",e);
        }
    }
    private short[] readFire(String name)throws Exception{
        try(InputStream in=appContext.getAssets().open(name,android.content.res.AssetManager.ACCESS_STREAMING)){
            byte[] data=new byte[8192];java.io.ByteArrayOutputStream out=new java.io.ByteArrayOutputStream();
            int n;while((n=in.read(data))>0)out.write(data,0,n);
            byte[] pcm=out.toByteArray();int usable=pcm.length&~3;
            short[] samples=new short[usable/2];
            for(int i=0;i<usable;i+=2)samples[i/2]=(short)((pcm[i]&255)|((pcm[i+1]&255)<<8));
            return samples;
        }
    }
}
