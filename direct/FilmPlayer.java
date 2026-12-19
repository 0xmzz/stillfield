package dev.stillfield.direct;

import android.content.Context;
import android.content.res.AssetFileDescriptor;
import android.graphics.SurfaceTexture;
import android.media.AudioManager;
import android.media.MediaCodecInfo;
import android.media.MediaCodecList;
import android.media.MediaPlayer;
import android.util.Log;
import android.view.Surface;

/** One local decoder shared by both eyes. Only First Breath has location sound. */
final class FilmPlayer {
    private static final String TAG = "StillfieldFilm";
    private static final String[] ASSETS = {"First-Breath.mp4","dissolution.mp4","transcendence.mp4","revelation.mp4"};
    private final Context context;
    private MediaPlayer player;
    private SurfaceTexture texture;
    private Surface surface;
    private int scene = -1;
    private int textureName;
    private boolean failed;
    private boolean frameAvailable;
    private boolean locationSound;
    private final boolean canDecode8K;
    private final boolean[] useOriginal = new boolean[ASSETS.length];

    FilmPlayer(Context context) {
        this.context = context.getApplicationContext();
        canDecode8K = hasDecoder();
    }

    private static boolean hasDecoder() {
        try {
            for(MediaCodecInfo c:new MediaCodecList(MediaCodecList.REGULAR_CODECS).getCodecInfos()){
                if(c.isEncoder() || !c.isHardwareAccelerated())continue;
                for(String mime:c.getSupportedTypes())if("video/hevc".equalsIgnoreCase(mime)){
                    MediaCodecInfo.VideoCapabilities video=c.getCapabilitiesForType(mime).getVideoCapabilities();
                    if(video!=null && video.areSizeAndRateSupported(7680,3292,24.))return true;
                }
            }
        } catch(RuntimeException e) { Log.w(TAG,"Unable to query 8K support",e); }
        return false;
    }

    // Disable immediately on skip, audio handoff or loss of headset focus, even
    // if the renderer will not get another frame in which to release its player.
    synchronized void locationSound(boolean enabled) {
        locationSound = enabled;
        if(!enabled && player!=null && scene==0){
            try { player.setVolume(0f,0f); } catch(IllegalStateException ignored) {}
        }
    }

    /** Returns the SurfaceTexture bound to textureName, or null on failure. */
    synchronized SurfaceTexture surfaceFor(int nextScene, int nextTextureName) {
        if (nextScene < 0 || nextScene >= ASSETS.length || nextTextureName == 0) return null;
        if (failed) return null;
        if (texture != null && scene == nextScene && textureName == nextTextureName && !failed) return texture;
        stopLocked();
        try {
            texture = new SurfaceTexture(nextTextureName);
            texture.setOnFrameAvailableListener(source -> {
                synchronized (FilmPlayer.this) { if (source == texture) frameAvailable = true; }
            });
            surface = new Surface(texture);
            scene = nextScene;
            textureName = nextTextureName;
            prepareLocked(canDecode8K && !useOriginal[scene]);
            return failed ? null : texture;
        } catch (Exception e) {
            Log.w(TAG, "Muse clip unavailable: " + ASSETS[nextScene], e);
            failed = true;
            stopLocked();
            return null;
        }
    }

    // Each asset is seekable inside the APK. Reuse the GL surface during a
    // fallback, with at most one decoder and one attempt per source.
    private void prepareLocked(boolean high) {
        final String asset=(high?"8K/":"")+ASSETS[scene];
        try {
            texture.setDefaultBufferSize(high?7680:1680,high?3292:720);
            player = new MediaPlayer();
            player.setAudioStreamType(AudioManager.STREAM_MUSIC);
            player.setVolume(0f, 0f);
            player.setLooping(false);
            player.setSurface(surface);
            player.setOnErrorListener((mp, what, extra) -> {
                synchronized (FilmPlayer.this) {
                    if(mp==player)retryLocked(high,asset+" error "+what+"/"+extra);
                }
                return true;
            });
            AssetFileDescriptor afd = context.getAssets().openFd(asset);
            try {
                player.setDataSource(afd.getFileDescriptor(), afd.getStartOffset(), afd.getLength());
            } finally { afd.close(); }
            player.setOnPreparedListener(mp -> {
                synchronized (FilmPlayer.this) {
                    if (!failed && mp == player) {
                        try {
                            float gain = scene==0 && locationSound ? .8f : 0f;
                            mp.setVolume(gain, gain);
                            mp.start();
                            Log.i(TAG, "Started " + asset+" "+mp.getVideoWidth()+"x"+mp.getVideoHeight());
                        }
                        catch (IllegalStateException e) { retryLocked(high,asset+" start failed"); }
                    }
                }
            });
            player.prepareAsync();
        } catch (Exception e) {
            retryLocked(high,asset+" unavailable: "+e.getClass().getSimpleName());
        }
    }

    private void retryLocked(boolean high,String reason){
        Log.w(TAG,reason);
        if(!high || scene<0){failed=true;return;}
        useOriginal[scene]=true;
        releasePlayerLocked();
        frameAvailable=false;
        prepareLocked(false);
    }

    synchronized boolean failed() { return failed; }
    synchronized boolean consumeFrameAvailable() {
        if (!frameAvailable) return false;
        frameAvailable = false;
        return true;
    }
    synchronized void close() {
        stopLocked();
        failed = false;
        frameAvailable = false;
    }

    private void releasePlayerLocked() {
        if (player != null) {
            try { player.setSurface(null); } catch (Exception ignored) {}
            try { player.stop(); } catch (Exception ignored) {}
            try { player.release(); } catch (Exception ignored) {}
        }
        player = null;
    }
    private void stopLocked() {
        releasePlayerLocked();
        if (surface != null) { try { surface.release(); } catch (Exception ignored) {} }
        surface = null;
        if (texture != null) { try { texture.release(); } catch (Exception ignored) {} }
        texture = null;
        scene = -1;
        textureName = 0;
        frameAvailable = false;
    }
}
