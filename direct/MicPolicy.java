package dev.stillfield.direct;

import android.content.Context;
import android.media.*;
import android.os.Handler;
import android.util.Log;
import java.util.*;

// WebView owns AudioRecord. Match the new recording configuration at mic
// startup. Do not assign other clients' silencing to this user if ambiguous.
final class MicPolicy extends AudioManager.AudioRecordingCallback {
    private final AudioManager audio;
    private final Handler ui;
    private final Set<Integer> initial=new HashSet<>();
    private boolean registered;
    private int ours=-1;
    volatile boolean silenced;
    MicPolicy(Context context,Handler handler){
        audio=context.getSystemService(AudioManager.class);ui=handler;
    }
    void start(){
        stop();
        if(audio==null)return;
        try{
            for(AudioRecordingConfiguration c:audio.getActiveRecordingConfigurations())
                initial.add(c.getClientAudioSessionId());
            audio.registerAudioRecordingCallback(this,ui);registered=true;
        }catch(RuntimeException ignored){Log.w("StillfieldDirect","Using microphone track status only");}
    }
    void stop(){
        if(registered)try{audio.unregisterAudioRecordingCallback(this);}catch(RuntimeException ignored){}
        registered=false;initial.clear();ours=-1;silenced=false;
    }
    @Override public void onRecordingConfigChanged(List<AudioRecordingConfiguration> configs){
        if(!registered)return;
        AudioRecordingConfiguration candidate=null;
        for(AudioRecordingConfiguration c:configs){
            int id=c.getClientAudioSessionId();
            if(ours>=0 ? id!=ours : initial.contains(id))continue;
            if(candidate!=null){silenced=false;return;}
            candidate=c;
        }
        if(candidate==null){silenced=false;return;}
        ours=candidate.getClientAudioSessionId();
        silenced=candidate.isClientSilenced();
    }
}
