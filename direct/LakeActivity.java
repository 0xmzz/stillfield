package dev.stillfield.direct;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.*;
import android.net.Uri;
import android.os.*;
import android.util.Log;
import android.view.*;
import android.webkit.*;
import android.widget.Toast;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.Calendar;
import java.util.TimeZone;
import org.json.*;

public final class LakeActivity extends Activity {
    private static final String TAG="StillfieldDirect";
    private static final String ORIGIN="https://appassets.androidplatform.net";
    private static final int MIC=85,HOME=0,TOOLS=1,MIX=2,LOG=3;
    private static final int NEARBY=86,BAND=4,PICK=5,REPORT=6;
    private static final int CHECK_INTRO=7,CHECK_RESULT=8,CHART=9,SKIES=10,WORLDS=11;
    private static final String[] WORLDS_LABEL={"Journey","Dissolution","Transcendence","Revelation","Original lake","Campfire","Ember Tide"};
    private static final int CAMP=5;
    private static final int TIDE=6;
    private volatile boolean campActive;
    private boolean emberTide=true;
    private final FireTrace fireTrace=new FireTrace();
    private boolean micLost;
    private int worldChoice;
    // The public build plays procedural skies, with no private film library.
    private static final boolean FILMS=false;
    private final Afterglow skies=new Afterglow(FILMS);
    private FilmPlayer film;
    private boolean savedForChart;
    private int lastFilmSerial;
    private boolean filmInSession;
    private final SessionChart chart=new SessionChart();
    private boolean afterEnd=false;
    private static final String CHECK_IDLE="{\"state\":\"idle\"}";
    private boolean usbCheck=false;
    private String checkSnapshot=CHECK_IDLE;
    private long checkExpires=0;
    private JSONObject fitResult;
    private static final int FIND=1,RETRY=2;
    private static final String[] DISPLAYS={"Auto · Dubai","Day","Warm","Red","Red nights · Dubai","Auto · Headset","Red nights · Headset"};
    private final Handler ui=new Handler(Looper.getMainLooper());
    private final Hud hud=new Hud();
    private WebView engine;
    private SongPlayer songs;
    private MicPolicy micPolicy;
    private HeartLink heart;
    private boolean nearbyPending=false,nearbyDenied=false;
    private int heartAction;
    private JSONArray heartRows=new JSONArray();
    private SharedPreferences prefs;
    private volatile boolean dead=false;
    // AgeAccess is deliberately fail-closed. Until its one-shot callback says
    // "allowed", this activity is an ambient-only Campfire with no WebView,
    // mic policy, Bluetooth link, journal, or interactive controls.
    private AgeAccess ageAccess;
    private boolean ageResolved=false,ambientOnly=true;
    private int normalWorldChoice;
    private final Runnable ambientTick=new Runnable(){
        @Override public void run(){
            if(dead||!ambientOnly||!foreground||!focused||!started)return;
            float t=SystemClock.elapsedRealtime()*.001f;
            float glow=.24f+.06f*(float)Math.sin(t*.32);
            animateXR(.45f,.16f,.48f,.06f,glow,0,0,0);
            if(songs!=null){
                songs.camp(true,.08f,.28f,0,.18f,
                    .04f*(float)Math.sin(t*.21),"rest");
                songs.surf(true);
            }
            ui.postDelayed(this,100);
        }
    };
    private boolean started=false,foreground=false,focused=false,ready=false,active=false;
    private boolean grant=false,pending=false,calibration=false,preview=false,show=true,stopping=false;
    private boolean autoPending=true,quickOpen=true,heard=false,resumeAfterSetup=false;
    private int afterStop=HOME;
    private boolean sound,phones,single,reverseSpeakers,reversePhones;
    private boolean guide=true,mixedCheck=false,campTracker=true;
    private final PhaseGuide phaseGuide=new PhaseGuide();
    private String phaseCaption="";
    private boolean captions=true;
    private int campRound=1,campCount=0;
    private String campPhase="breathing";
    private float campPhaseTime=0;
    private boolean campEstimated;
    private int screen=HOME,display,lastNight=-1;
    private long grantedAt=0,lastPress=0,lastPaint=0;
    private long resetArmedAt=0;
    private String resetStatus="";
    private String note="",top="",sub="";
    // Buttons stay in place. Only the engine decides if a label is usable.
    private boolean canCorrect=false,targets=false;
    private String[] history={};
    private native boolean beginXR(Bitmap lake,Bitmap readout);
    private native void stopXR();
    private native void foregroundXR(boolean yes);
    private native void centerXR();
    private native void skiesXR(int introMs);
    private native void sereneXR(int clip,int durationMs);
    private native void worldXR(int mode);
    private native void emberTideXR(boolean enabled);
    private native float responseXR(float opening,float flow,float pulse,float energy,float rate,float depth,float bloom,
                                   float wind,float heat,float ignition,float growth,float bed,float dusk,float glow,
                                   float drawIn,float soft,float rustle,float fade,float beat,long[] trace);
    private native void watchXR(boolean enabled);
    private native void paintXR(Bitmap image,boolean show,boolean pointer,int night,boolean gauge,boolean fireside,boolean campTracker);
    private native void animateXR(float fill,float level,float still,float back,float warm,float lift,float drop,float pan);

    private boolean useDeviceClock(){return display>=5;}
    private int night(){
        if(display==1)return 0;
        if(display==2)return 2;
        if(display==3)return 1;
        TimeZone zone=useDeviceClock()?TimeZone.getDefault():TimeZone.getTimeZone("Asia/Dubai");
        int h=Calendar.getInstance(zone).get(Calendar.HOUR_OF_DAY);
        return (h>=20||h<7)?(display==4||display==6?1:2):0;
    }
    private final Runnable clockTick=new Runnable(){
        @Override public void run(){
            if(dead||!foreground)return;
            if(lastNight!=night())redraw();
            ui.postDelayed(this,30000);
        }
    };
    private void save(){
        prefs.edit().putBoolean("sound",sound).putBoolean("phones",phones).putBoolean("single",single)
            .putBoolean("reverseSpeakers",reverseSpeakers).putBoolean("reversePhones",reversePhones)
            .putBoolean("guide",guide).putBoolean("mixedCheck",mixedCheck).putInt("display",display)
            .putInt("worldChoice",worldChoice).putBoolean("emberTide",emberTide).apply();
    }
    private boolean reversed(){return phones?reversePhones:reverseSpeakers;}
    private void reverse(boolean enabled){
        if(phones)reversePhones=enabled;else reverseSpeakers=enabled;
    }
    private String options(){
        return "{\"sound\":"+(preview||sound)+",\"headphones\":"+phones+",\"hear\":\""+(single?"single":"both")+
            "\",\"reverseDirections\":"+(reversed()&&!single)+",\"calibrating\":"+calibration+
            ",\"usbCheck\":"+(calibration&&usbCheck)+",\"campfire\":"+campActive+",\"emberTide\":"+(campActive&&emberTide)+
            ",\"mouth\":"+(!mixedCheck)+",\"guide\":"+guide+
            ",\"heart\":"+(!preview&&!calibration&&withHeart())+",\"handsFree\":"+(!preview&&!calibration)+"}";
    }
    // The intent only presents an invitation. Only a tap in the focused
    // headset authorizes one mic check. Never expose a normal lake session.
    private void inviteCheck(Intent intent){
        if(ambientOnly||!ageResolved||intent==null||!intent.getBooleanExtra("stillfieldCheck",false))return;
        intent.removeExtra("stillfieldCheck");
        if(dead||pending||grant||nearbyPending||stopping||preview||calibration)return;
        if(active){
            if(screen==HOME&&!heard){mixedCheck=false;afterStop=CHECK_INTRO;stop();}
            return;
        }
        if(screen!=HOME&&screen!=CHECK_RESULT&&screen!=CHECK_INTRO)return;
        mixedCheck=false;setup(CHECK_INTRO);
    }
    @Override protected void onNewIntent(Intent intent){
        super.onNewIntent(intent);
        if(!ambientOnly&&ageResolved)inviteCheck(intent);
    }
    private void clearCheck(){
        usbCheck=false;checkSnapshot=CHECK_IDLE;checkExpires=0;
    }
    private void cancelCheck(){
        if(!usbCheck&&screen!=CHECK_INTRO)return;
        clearCheck();
        checkSnapshot="{\"state\":\"cancelled\"}";
        checkExpires=SystemClock.elapsedRealtime()+15000;
    }
    private void endWatch(String state){
        if(!fireTrace.finish(state))return;
        watchXR(false);
        if(!dead)js("window.engine.watchFire(false)");
        int token=fireTrace.token();
        ui.postDelayed(()->{if(fireTrace.token()==token)fireTrace.clear();},60000);
    }
    @Override public void dump(String prefix,FileDescriptor fd,PrintWriter writer,String[] args){
        if(ambientOnly||!ageResolved)return;
        // This is a separate, shell-only operation. No launch intent, normal
        // bug report, mic check or ordinary session arms or reveals the trace.
        int idx=args==null?-1:java.util.Arrays.asList(args).indexOf("stillfield-fire");
        if(idx>=0){
            String op=idx+1<args.length?args[idx+1]:"status";
            if("arm".equals(op)&&active&&campActive&&screen==HOME&&focused&&foreground&&
                    !stopping&&!dead&&fireTrace.buffer()==null){
                int token=fireTrace.arm();
                watchXR(true);js("window.engine.watchFire(true)");
                ui.postDelayed(()->{if(fireTrace.token()==token)endWatch("limit");},300000);
            }
            if("clear".equals(op)){endWatch("stopped");fireTrace.clear();}
            if("stop".equals(op))endWatch("stopped");
            int from=Integer.MAX_VALUE;
            if("read".equals(op)&&idx+2<args.length)
                try{from=Integer.parseInt(args[idx+2]);}catch(NumberFormatException ignored){}
            fireTrace.dump(writer,from);
            return;
        }
        if(args!=null&&java.util.Arrays.asList(args).contains("stillfield-check")){
            String value=screen==CHECK_INTRO?"{\"state\":\"ready\"}":
                SystemClock.elapsedRealtime()<checkExpires?checkSnapshot:CHECK_IDLE;
            writer.println(prefix+"STILLFIELD_CHECK "+value);
            return;
        }
        super.dump(prefix,fd,writer,args);
    }
    private long openedAt;
    @Override public void onCreate(Bundle b){
        openedAt=SystemClock.elapsedRealtime();
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON|WindowManager.LayoutParams.FLAG_FULLSCREEN);
        getWindow().getDecorView().setSystemUiVisibility(5894);
        prefs=getSharedPreferences("direct",MODE_PRIVATE);
        sound=prefs.getBoolean("sound",true);phones=prefs.getBoolean("phones",false);
        single=prefs.getBoolean("single",false);
        guide=prefs.getBoolean("guide",true);
        campTracker=prefs.getBoolean("campTracker",true);
        captions=prefs.getBoolean("phaseCaptions",true);
        // Start this upgrade by the fire. Remember any later choice as usual.
        if(!prefs.getBoolean("campIntroduced",false))
            prefs.edit().putInt("worldChoice",CAMP).putBoolean("campIntroduced",true).apply();
        worldChoice=Math.max(0,Math.min(CAMP,prefs.getInt("worldChoice",CAMP)));
        normalWorldChoice=worldChoice;
        emberTide=prefs.getBoolean("emberTide",true);
        mixedCheck=prefs.getBoolean("mixedCheck",false);
        reverseSpeakers=prefs.getBoolean("reverseSpeakers",false);
        reversePhones=prefs.getBoolean("reversePhones",false);
        display=Math.max(0,Math.min(DISPLAYS.length-1,prefs.getInt("display",0)));
        try{
            System.loadLibrary("openxr_loader");
            System.loadLibrary("stillfield");
            Bitmap image;
            BitmapFactory.Options decode=new BitmapFactory.Options();
            decode.inScaled=false;decode.inPreferredConfig=Bitmap.Config.ARGB_8888;
            try(InputStream s=getAssets().open("lake.png")){image=BitmapFactory.decodeStream(s,null,decode);}
            if(worldChoice==CAMP)hud.begin("kindling");
            else hud.idle("Opening the lake","","");
            if(FILMS)film=new FilmPlayer(this);
            started=beginXR(image,hud.bitmap);
            if(image!=null)image.recycle();
            if(!started){failed("Could not start the renderer");return;}
            if(worldChoice==CAMP){emberTideXR(emberTide);worldXR(CAMP);}
            songs=new SongPlayer(this);
            // Fail closed into a usable fire while AgeAccess resolves. The
            // normal WebView/mic/BLE stack is created only from onAgeAccess.
            startAmbient();
            ageAccess=new AgeAccess(this,this::onAgeAccess);
            ageAccess.start();
            Log.i(TAG,"Activity created. OpenXR and age gate starting");
        }catch(Exception|LinkageError err){Log.e(TAG,"Startup",err);failed("Could not load the lake");}
    }
    private void failed(String s){
        Log.e(TAG,s);Toast.makeText(this,s+". Reopen Stillfield Direct.",Toast.LENGTH_LONG).show();
        finish();
    }
    /** One-shot AgeAccess result. The callback is already delivered on UI. */
    private void onAgeAccess(boolean allowed){
        if(dead||ageResolved)return;
        ageResolved=true;
        if(!allowed){
            startAmbient();
            return;
        }
        ambientOnly=false;
        // Ambient startup temporarily forces Campfire; restore the user's
        // saved world and normal interaction state before opening the engine.
        worldChoice=normalWorldChoice;
        campActive=false;active=false;stopping=false;screen=HOME;
        show=true;heard=false;quickOpen=true;micLost=false;
        ui.removeCallbacks(ambientTick);
        if(songs==null)songs=new SongPlayer(this);
        songs.camp(false,0,0,0);
        songs.surf(false);
        micPolicy=new MicPolicy(this,ui);
        if(Build.VERSION.SDK_INT>=31 && getPackageManager().hasSystemFeature(PackageManager.FEATURE_BLUETOOTH_LE)){
            try{heart=new HeartLink(this,ui,this::heartChanged,this::heartSample);}
            catch(RuntimeException ignored){Log.w(TAG,"Optional Bluetooth unavailable");}
        }
        try{
            inviteCheck(getIntent());
            prepareEngine();
            redraw();
        }catch(IOException err){failed("Could not load the lake");}
    }
    /** Ambient is the safe default and the complete child/unknown experience. */
    private void startAmbient(){
        ambientOnly=true;
        campActive=true;
        active=false;stopping=false;pending=grant=calibration=preview=false;
        screen=HOME;show=false;heard=false;quickOpen=false;micLost=false;
        worldChoice=CAMP;
        worldXR(CAMP);emberTideXR(emberTide);
        if(songs==null)songs=new SongPlayer(this);
        songs.allow(false);
        animateXR(.45f,.16f,.48f,.06f,.24f,0,0,0);
        paintXR(null,false,false,night(),false,true,false);
        ui.removeCallbacks(ambientTick);
        updateAmbientAudio();
    }
    private void updateAmbientAudio(){
        if(!ambientOnly||dead||songs==null)return;
        ui.removeCallbacks(ambientTick);
        boolean playing=foreground&&focused&&started;
        songs.allow(playing&&sound);
        if(playing)ambientTick.run();
    }
    // Private foreground audio engine. No INTERNET permission, browser intent
    // or external navigation. The only document is compiled into this APK.
    private void prepareEngine() throws IOException{
        engine=new WebView(this);
        engine.setBackgroundColor(0xff061322);
        setContentView(engine);
        WebSettings w=engine.getSettings();
        w.setJavaScriptEnabled(true);w.setDomStorageEnabled(true);
        w.setAllowFileAccess(false);w.setAllowContentAccess(false);w.setBlockNetworkLoads(true);
        w.setMediaPlaybackRequiresUserGesture(false);
        w.setJavaScriptCanOpenWindowsAutomatically(false);
        engine.setWebViewClient(new WebViewClient(){
            @Override public boolean shouldOverrideUrlLoading(WebView v,WebResourceRequest req){return true;}
            @Override public WebResourceResponse shouldInterceptRequest(WebView v,WebResourceRequest req){
                return new WebResourceResponse("text/plain","utf-8",new ByteArrayInputStream(new byte[0]));
            }
            @Override public void onPageFinished(WebView v,String url){
                v.evaluateJavascript("[isSecureContext,typeof navigator.mediaDevices?.getUserMedia,typeof AudioContext,typeof window.engine?.start].join(',')",
                    caps->Log.i(TAG,"Local capabilities "+caps));
            }
            @Override public boolean onRenderProcessGone(WebView v,RenderProcessGoneDetail d){
                engine=null;if(v.getParent() instanceof ViewGroup)((ViewGroup)v.getParent()).removeView(v);
                v.destroy();failed("Audio engine stopped");return true;
            }
        });
        engine.setWebChromeClient(new WebChromeClient(){
            @Override public void onPermissionRequest(PermissionRequest r){
                Uri uri=r.getOrigin();
                if(dead||!foreground||!focused||!active||preview||stopping||
                    !"https".equals(uri.getScheme())||!"appassets.androidplatform.net".equals(uri.getAuthority())||
                    checkSelfPermission(Manifest.permission.RECORD_AUDIO)!=PackageManager.PERMISSION_GRANTED){
                    r.deny();return;
                }
                for(String resource:r.getResources()){
                    if(PermissionRequest.RESOURCE_AUDIO_CAPTURE.equals(resource)){
                        r.grant(new String[]{resource});return;
                    }
                }
                r.deny();
            }
            @Override public boolean onConsoleMessage(ConsoleMessage m){
                if(m.messageLevel()==ConsoleMessage.MessageLevel.ERROR)
                    Log.w(TAG,"Engine error at "+m.lineNumber()+": "+m.message());
                return true;
            }
        });
        engine.addJavascriptInterface(new AudioBridge(),"Direct");
        ByteArrayOutputStream data=new ByteArrayOutputStream();
        try(InputStream input=getAssets().open("engine.html")){
            byte[] buf=new byte[16384];int n;while((n=input.read(buf))!=-1)data.write(buf,0,n);
        }
        engine.loadDataWithBaseURL(ORIGIN+"/engine/",new String(data.toByteArray(),StandardCharsets.UTF_8),
            "text/html","UTF-8",null);
    }
    private void js(String code){
        if(!dead&&engine!=null&&ready)engine.evaluateJavascript(code,null);
    }
    private void clearCorrections(){
        canCorrect=targets=false;hud.corrections(false,"","");
        resetStatus="";resetArmedAt=0;
    }
    private boolean withHeart(){return heart!=null&&heart.enabled();}
    private void heartChanged(){
        if(!dead&&foreground&&focused&&(!active||quickOpen||screen==TOOLS))redraw();
    }
    private void heartSample(int bpm,long at){
        if(!dead&&foreground&&focused&&active&&!stopping&&!preview&&!calibration)
            js("window.engine.heart("+bpm+","+at+")");
    }
    private boolean nearbyGranted(){
        return Build.VERSION.SDK_INT>=31&&checkSelfPermission(Manifest.permission.BLUETOOTH_SCAN)==PackageManager.PERMISSION_GRANTED
            &&checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT)==PackageManager.PERMISSION_GRANTED;
    }
    // Permission alone does not start capture. Require an active, focused XR
    // session, a ready engine, and the lake, never a setup or preview screen.
    private final Runnable wakeCheck=this::startWhenWorn;
    private void startWhenWorn(){
        ui.removeCallbacks(wakeCheck);
        if(dead||ambientOnly||!ageResolved||!foreground||!focused||!ready||!autoPending||active||stopping||
            pending||nearbyPending||grant||screen!=HOME||isFinishing())return;
        if(!getSystemService(PowerManager.class).isInteractive()){
            // OpenXR focus can precede display wake. Recheck all gates when it catches up.
            ui.postDelayed(wakeCheck,500);return;
        }
        autoPending=false;
        if(checkSelfPermission(Manifest.permission.RECORD_AUDIO)==PackageManager.PERMISSION_GRANTED)
            start(false,false);
    }
    private void lake(){
        if(ambientOnly)return;
        if(skies.running())stopSkies();
        if(screen==CHECK_INTRO)cancelCheck();
        if(screen==CHECK_RESULT){clearCheck();fitResult=null;}
        screen=HOME;
        clearCorrections();
        if(resumeAfterSetup){autoPending=true;resumeAfterSetup=false;}
        hud.invalidate();redraw();startWhenWorn();
    }
    private void setup(int target){
        if(ambientOnly||!ageResolved)return;
        if(active){
            // End capture before Android can show a Nearby Devices dialog.
            // An empty listening period creates no journal entry.
            resumeAfterSetup=true;
            afterStop=target;stop();return;
        }
        if(target==CHECK_INTRO){
            clearCheck();fitResult=null;autoPending=false;resumeAfterSetup=false;
        }
        clearCorrections();
        screen=target;nearbyDenied=false;heartAction=0;
        if(target==CHART){loadChart(0);return;}
        hud.invalidate();redraw();
        if(target==BAND&&heart!=null&&!withHeart()&&foreground&&focused)wantHeart(FIND);
    }
    private void loadChart(int index){
        if(ambientOnly||!ageResolved)return;
        screen=CHART;chart.loading();hud.invalidate();redraw();
        js("window.engine.report("+Math.max(0,index)+","+useDeviceClock()+");void 0");
    }
    private void stopSetFilm(){
        if(filmInSession)sereneXR(-1,0);
        filmInSession=false;
    }
    // Films are visual only during capture. This leaves Deep Waves, the mic,
    // the journal and the next set running on their own clocks.
    private void setFilm(JSONObject frame){
        if(!FILMS||preview||calibration||!foreground||!focused)return;
        int serial=frame.optInt("filmSerial",0);
        if(campActive||"unavailable".equals(frame.optString("phase"))){
            lastFilmSerial=Math.max(lastFilmSerial,serial);
            stopSetFilm();return;
        }
        if(serial<=lastFilmSerial)return;
        lastFilmSerial=serial;
        int clip=Afterglow.clip(serial);
        film.locationSound(false);
        sereneXR(clip,clip==0?Afterglow.INTRO:Afterglow.PART);
        filmInSession=true;
        Log.i(TAG,"Serene film "+Afterglow.NAMES[clip]);
    }
    // The standalone preview runs without capture.
    private void startSkies(boolean results){
        if(ambientOnly||!ageResolved||active||stopping||!foreground||!focused||dead||!ready||skies.running())return;
        worldXR(-1);
        autoPending=false;
        clearCorrections();
        screen=SKIES;
        skies.start(SystemClock.elapsedRealtime(),results);
        songs.select(phones);
        if(FILMS)film.locationSound(sound);
        scoreStarted=false;
        skiesXR(skies.introDuration());
        Log.i(TAG,"Three Skies started"+(results?" after save":" as preview"));
        hud.invalidate();skyTick.run();
    }
    private boolean scoreStarted;
    private final Runnable skyTick=new Runnable(){
        @Override public void run(){
            if(dead||screen!=SKIES||!skies.running())return;
            long now=SystemClock.elapsedRealtime();
            if(skies.finished(now)){finishSkies();return;}
            if(!scoreStarted&&skies.elapsed(now)>=Afterglow.INTRO){
                scoreStarted=true;
                if(FILMS)film.locationSound(false);
                songs.reflection(sound);
            }
            redraw();
            ui.postDelayed(this,Math.max(10,skies.nextTick(now)));
        }
    };
    private void stopSkies(){
        if(!skies.running())return;
        ui.removeCallbacks(skyTick);
        if(FILMS)film.locationSound(false);
        skies.stop();skiesXR(-1);songs.reflection(false);
    }
    private void finishSkies(){
        if(!skies.running())return;
        boolean results=skies.results();
        stopSkies();
        if(results){afterEnd=true;loadChart(0);}
        else {screen=TOOLS;hud.invalidate();redraw();}
    }
    private void wantHeart(int action){
        if(ambientOnly||!ageResolved||heart==null||nearbyPending||active)return;
        nearbyDenied=false;heartAction=action;
        if(nearbyGranted()){resumeHeart();return;}
        nearbyPending=true;redraw();
        requestPermissions(new String[]{Manifest.permission.BLUETOOTH_SCAN,Manifest.permission.BLUETOOTH_CONNECT},NEARBY);
    }
    private void resumeHeart(){
        if(dead||heart==null||!foreground||!focused||nearbyPending)return;
        heart.foreground(true);
        if(heartAction==0||active||screen!=BAND)return;
        int todo=heartAction;heartAction=0;
        if(!nearbyGranted()){nearbyDenied=true;redraw();return;}
        if(todo==FIND){screen=PICK;heart.scan();}
        else heart.reconnect();
        hud.invalidate();redraw();
    }
    private void suspendHeart(){
        if(heart==null)return;
        if(screen==PICK)screen=BAND;
        heart.foreground(false);
        hud.clearTrace();
    }
    private boolean bandMenu(){
        if(heart==null)return hud.choices("Heart rate unavailable","You can continue without a sensor","Back","");
        if(screen==PICK){
            String[] options={"Back",heart.scanning()?"Stop search":"Search again","","","",""};
            String[] seen=heart.choices();
            for(int j=0;j<Math.min(4,seen.length);j++)options[j+2]=seen[j];
            return hud.choices(seen.length>0?"Choose a sensor":heart.scanning()?"Finding heart sensors…":heart.status(),
                seen.length>0?"Choose one chest strap, watch or band. Pinch or tap the trigger.":
                "Wear your strap or turn on Bluetooth heart rate broadcast.",options);
        }
        String title=nearbyPending?"Allow nearby devices":nearbyDenied?"Nearby access off":"Heart rate   ·   "+heart.status();
        String hint=nearbyDenied?"Allow Nearby devices in app permissions to connect":
            heart.status().endsWith(" bpm")?"Live   ·   Choose Back to return   ·   Readings stay on this headset":
            "Wear your strap or enable HR Broadcast on your watch or band.";
        return hud.choices(title,hint,"Back",nearbyDenied?"Allow nearby devices":"Find sensor",withHeart()?"Reconnect":"",withHeart()?"Forget sensor":"");
    }
    private void bandTap(int i){
        if(screen==BAND){
            if(i==0){heartAction=0;lake();return;}
            else if(i==1)wantHeart(FIND);
            else if(i==2&&withHeart())wantHeart(RETRY);
            else if(i==3&&withHeart()){heart.forget();nearbyDenied=false;}
        }else if(i==0){
            heart.leaveSearch();lake();return;
        }else if(i==1){
            if(heart.scanning())heart.cancelScan();else heart.scan();
        }else if(i>=2&&i-2<heart.choices().length){
            heart.choose(i-2);screen=BAND;
        }
        hud.invalidate();redraw();
    }
    public final class AudioBridge {
        @JavascriptInterface public void checkSample(String raw){
            if(raw==null||raw.length()>384)return;
            ui.post(()->{
                if(dead||!foreground||!focused||!active||!calibration||stopping||!usbCheck)return;
                try {
                    JSONObject sample=new JSONObject(raw);
                    sample.put("state","sampling");
                    checkSnapshot=sample.toString();
                    checkExpires=SystemClock.elapsedRealtime()+1800;
                }catch(JSONException ignored){}
            });
        }
        @JavascriptInterface public void checkReport(String raw){
            if(raw==null||raw.length()>1024)return;
            ui.post(()->{
                if(dead||!foreground||!focused||!active||!calibration||stopping)return;
                try {
                    JSONObject report=new JSONObject(raw);
                    if(report.optJSONObject("detail")==null)return;
                    fitResult=report;
                    if(usbCheck){
                        checkSnapshot="{\"state\":\"done\",\"report\":"+report+"}";
                        checkExpires=SystemClock.elapsedRealtime()+120000;
                        usbCheck=false;
                    }
                }catch(JSONException ignored){}
            });
        }
        @JavascriptInterface public void calibrated(){
            // A newly validated four-class model carries its own orientation.
            ui.post(()->{if(!dead&&calibration){reverse(false);single=false;save();}});
        }
        @JavascriptInterface public long heartClock(){return SystemClock.elapsedRealtime();}
        @JavascriptInterface public void chart(String raw){
            JSONObject data;
            try{data=new JSONObject(raw);}
            catch(JSONException e){data=new JSONObject();}
            final JSONObject updated=data;
            ui.post(()->{if(!dead&&screen==CHART){chart.show(updated);hud.invalidate();redraw();}});
        }
        @JavascriptInterface public void heartRows(String raw){
            try{
                JSONArray rows=new JSONArray(raw);
                ui.post(()->{if(!dead&&screen==REPORT){heartRows=rows;redraw();}});
            }catch(JSONException ignored){}
        }
        @JavascriptInterface public int passage(int cue){
            return dead||songs==null?-1:songs.request(cue);
        }
        @JavascriptInterface public boolean micSilenced(){
            return !dead&&micPolicy!=null&&micPolicy.silenced;
        }
        @JavascriptInterface public void ready(){
            ui.post(()->{if(!dead){ready=true;Log.i(TAG,"Audio engine ready");redraw();startWhenWorn();}});
        }
        @JavascriptInterface public void sessionSaved(){
            ui.post(()->{if(!dead&&stopping&&afterStop==CHART)savedForChart=true;});
        }
        @JavascriptInterface public void status(String kind,String message){
            ui.post(()->{
                if(dead)return;
                if(kind.equals("error")||kind.equals("ended")){
                    endWatch("error".equals(kind)?"error":"ended");
                    stopSetFilm();
                    worldXR(-1);
                    songs.allow(false);micPolicy.stop();
                    hud.clearTrace();hud.guide(null,false,false);
                    clearCorrections();
                    if(usbCheck)cancelCheck();
                    screen=calibration&&fitResult!=null?CHECK_RESULT:HOME;
                    active=stopping=calibration=preview=campActive=micLost=false;show=true;
                    animateXR(.45f,0,.24f,0,0,0,0,0);
                    note=message;
                    if(kind.equals("error"))Log.w(TAG,"Audio engine: "+message);
                    int target=afterStop;afterStop=HOME;
                    if(target==CHART){
                        if(savedForChart&&foreground&&focused&&kind.equals("ended")){
                            afterEnd=true;loadChart(0);return;
                        }
                        target=HOME;
                    }
                    if(target!=HOME&&foreground&&focused){
                        setup(target);return;
                    }
                }else if(active&&kind.equals("starting"))top=message;
                else return;
                redraw();startWhenWorn();
            });
        }
        @JavascriptInterface public void frame(String raw){
            if(dead)return;
            try{
                JSONObject b=new JSONObject(raw);
                float energy=number(b,"breathEnergy"),rate=number(b,"breathRate");
                float depth=number(b,"breathDepth"),bloom=number(b,"breathBloom");
                float wind=number(b,"fireWind"),heat=number(b,"fireHeat"),ignition=number(b,"fireCatch");
                float rustle=number(b,"fireRustle");
                long[] trace=fireTrace.buffer();
                boolean lost="unavailable".equals(b.optString("phase"));
                float impactPan=responseXR((float)b.optDouble("worldOpen",.38),number(b,"worldFlow"),number(b,"worldPulse"),
                    energy,rate,depth,bloom,wind,heat,ignition,number(b,"fireGrowth"),
                    number(b,"fireBed"),number(b,"fireQuiet"),number(b,"fireReturn"),
                    number(b,"fireDraw"),number(b,"fireSoft"),rustle,number(b,"fireFade"),number(b,"fireBeat"),trace);
                if(trace!=null&&campActive&&b.has("trace")){
                    JSONArray row=b.optJSONArray("trace");
                    if(row!=null && row.length()==20 && fireTrace.add(trace,b.optInt("round",1),row.toString())){
                        int token=fireTrace.token();
                        ui.post(()->{if(fireTrace.token()==token)endWatch("complete");});
                    }
                }
                // Feed both renderers before the slower text/bitmap refresh.
                if(songs!=null){
                    songs.camp(campActive&&b.optBoolean("campfire")&&!lost,wind,heat,ignition,
                               number(b,"fireQuiet"),impactPan,b.optString("campPhase","breathing"));
                    // Shore ambience follows the visible Campfire world even
                    // when the microphone phase is temporarily unavailable.
                    songs.surf(campActive&&b.optBoolean("campfire"));
                    if(!campActive&&b.optBoolean("liveTone"))songs.response(energy,rate,depth,bloom);
                    else songs.response(0,0,0,0);
                }
                animateXR(number(b,"fill"),number(b,"level"),number(b,"still"),number(b,"returning"),
                    number(b,"warm"),number(b,"lift"),number(b,"drop"),number(b,"pan"));
                long now=SystemClock.uptimeMillis();
                if(now-lastPaint<100)return;
                lastPaint=now;
                String first=b.optString("top",""),second=b.optString("sub","");
                boolean tracked=b.optBoolean("heard");
                boolean opening=SessionInput.opening(tracked,b.optDouble("elapsed",0));
                JSONObject pulse=b.optJSONObject("pulse");
                JSONObject pace=b.optJSONObject("pace");
                ui.post(()->{
                    if(dead||!active||stopping)return;
                    boolean eligible=b.optBoolean("canCorrect")&&screen==HOME&&active&&
                        !preview&&!calibration&&!stopping;
                    String accepted=b.optString("corrected","");
                    String note=b.optString("tapNote","");
                    hud.sample(pulse);
                    campRound=b.optInt("round",1);
                    campCount=b.optInt("count",0);
                    campPhase=b.optString("campPhase","breathing");
                    campPhaseTime=(float)b.optDouble("campSeconds",0);
                    campEstimated=b.optBoolean("campEstimated");
                    if(campActive&&campTracker&&captions&&screen==HOME&&focused&&foreground){
                        phaseCaption=phaseGuide.update(SystemClock.elapsedRealtime(),campRound,campCount,campPhase,
                            tracked,lost||b.optBoolean("guideBlocked"),b.optBoolean("guideActive"),
                            number(b,"guideStrength"),campEstimated);
                    }else phaseCaption="";
                    if(tracked&&!heard&&!preview&&!calibration&&foreground&&focused)worldXR(worldChoice);
                    heard|=tracked;quickOpen=quickOpen&&opening&&!heard;
                    setFilm(b);
                    micLost=lost;
                    // The tracker shader reveals Tools only after a deliberate hover.
                    hud.guide(pace,!preview,calibration);
                    targets=!campActive&&b.optBoolean("targets")&&screen==HOME&&!preview&&!calibration;
                    canCorrect=eligible&&targets;
                    hud.corrections(targets,canCorrect,accepted,note);
                    top=first;sub=second;
                    if(screen==HOME)redraw();
                });
            }catch(JSONException bad){Log.w(TAG,"Invalid frame");}
        }
        @JavascriptInterface public void history(String raw){
            try{
                JSONArray a=new JSONArray(raw);
                String[] lines=new String[Math.min(5,a.length())];
                for(int i=0;i<lines.length;i++)lines[i]=a.optString(i);
                ui.post(()->{if(!dead&&screen==LOG){history=lines;redraw();}});
            }catch(JSONException ignored){}
        }
        private float number(JSONObject o,String key){return (float)o.optDouble(key,0);}
    }
    private void redraw(){
        if(!started||dead)return;
        if(ambientOnly){
            // No HUD, pointer, timer, breath phase, journal, or menu exists
            // before an allowed age result (and never exists for CH/unknown).
            paintXR(null,false,false,night(),false,true,false);
            return;
        }
        boolean visible=true,changed=false;
        boolean welcome=screen==HOME&&ready&&!grant&&!pending&&!nearbyPending&&!stopping&&
            (!active||(!preview&&!calibration&&quickOpen&&show));
        if(screen==HOME&&!active&&autoPending&&worldChoice==CAMP&&!pending&&!grant&&
           checkSelfPermission(Manifest.permission.RECORD_AUDIO)==PackageManager.PERMISSION_GRANTED)
            changed=hud.begin("kindling");
        else if(screen==SKIES)changed=hud.skies(skies,SystemClock.elapsedRealtime());
        else if(screen==CHECK_INTRO)changed=hud.checkIntro(ready);
        else if(screen==CHECK_RESULT)changed=hud.checkResult(fitResult);
        else if(screen==LOG)changed=hud.history(history,useDeviceClock()?"Headset time":"Dubai time");
        else if(screen==CHART)changed=chart.draw(hud);
        else if(screen==REPORT)changed=hud.heartHistory(heartRows,useDeviceClock()?"Headset time":"Dubai time");
        else if(screen==BAND||screen==PICK)changed=bandMenu();
        else if(screen==MIX)changed=hud.choices("Audio and tracking",
            phones?"Deep Waves   ·   Stereo headphones":"Deep Waves   ·   Built-in speakers",
            sound?"Sound on":"Sound off",phones?"Headphones":"Speakers",
            reversed()&&!single?"Undo flip":"Flip in / out",single?"One sound":"In and out","Preview waves","Back",
            guide?"Breath bar · On":"Breath bar · Off",mixedCheck?"Nose + mouth":"Mouth only");
        else if(screen==WORLDS)changed=hud.choices("Breathing worlds",
            "Now   ·   "+(worldChoice==CAMP&&emberTide?"Ember Tide":WORLDS_LABEL[worldChoice])+
            (campActive?"      /      Both fires keep your set going":""),
            "Back",WORLDS_LABEL[0],WORLDS_LABEL[1],WORLDS_LABEL[2],WORLDS_LABEL[3],WORLDS_LABEL[4],
            WORLDS_LABEL[CAMP],WORLDS_LABEL[TIDE]);
        else if(screen==TOOLS){
            if(active&&!calibration)changed=hud.choices("Session",campActive?
                "Breathe naturally   ·   A soft exhale moves the fire   ·   Rest as long as you like":
                "End session opens your chart","Continue","End session",
                "Light · "+DISPLAYS[display],"Recenter",campActive?(!campTracker?"Show guide":captions?"Numbers only":"Hide tracker"):(show?"Hide numbers":"Show numbers"),"Worlds",
                withHeart()?"Heart rate · "+heart.status():"Connect heart rate","Save and open tools");
            else changed=hud.choices("Stillfield",resetStatus.isEmpty()?
                "Tap to choose   ·   Hold the mic check to reset tap learning":resetStatus,
                "Back","Preview skies","Light · "+DISPLAYS[display],
                "Audio and tracking",mixedCheck?"Nose + mouth check":"Mouth check","History",
                withHeart()?"Heart rate · "+heart.status():"Connect heart rate","Session charts");
            if(changed&&campActive&&active&&!calibration)hud.campSound(sound);
        }else if(welcome){
            String label=withHeart()?"Heart rate":"Connect sensor";
            String detail=withHeart()?heart.status():"Heart rate · Bluetooth";
            changed=hud.welcome(active?top:"Pinch to begin",active?sub:
                note.isEmpty()?"Point with either hand and pinch to choose":note,label,detail,active);
        }else if(active){
            changed=campActive&&!stopping?hud.campfireLive(withHeart()?heart.status():"",campRound,campCount,
                    campPhase,campPhaseTime,campTracker,campEstimated,emberTide,micLost,phaseCaption):
                hud.live(stopping?"Finishing…":top,stopping?"":sub,
                calibration&&!stopping?(usbCheck?"PC check   ·   Follow the cues":"Mic check   ·   Follow the cues"):
                !preview&&!stopping&&withHeart()?"Heart rate   ·   "+heart.status():"",show||preview||calibration||stopping||micLost);
        }else{
            changed=hud.idle(!ready?"Preparing sound…":pending?"Allow microphone access":grant?"Returning to the lake":
                "Pinch or press the trigger to begin",note.isEmpty()?
                (sound?"":"Sound off    ·    ")+"Point at Tools and hold a pinch":note,
                ready&&!pending&&!grant?(sound?"Deep Waves   ·   ":"")+(withHeart()?"Heart rate   ·   "+heart.status()+"   ·   ":"")+"Mic starts on tap   ·   On this headset only":"");
        }
        int mode=night();
        if(changed||mode!=lastNight)
            paintXR(changed?hud.bitmap:null,visible,!stopping,mode,screen==HOME&&active&&heard&&show&&!stopping&&!campActive,
                campActive&&screen==HOME&&!stopping,
                campActive&&screen==HOME&&campTracker&&!stopping);
        lastNight=mode;
    }
    private void chooseWorld(int choice){
        // Campfire and Ember Tide share one live journey. Switching style
        // keeps breath counters, correction state, audio and phase timing.
        if(choice==CAMP||choice==TIDE){
            emberTide=choice==TIDE;
            choice=CAMP;
            if(active&&!calibration&&!preview&&campActive){
                emberTideXR(emberTide);save();screen=HOME;hud.invalidate();redraw();return;
            }
        }
        boolean wasCamp=campActive;
        worldChoice=choice;
        screen=HOME;
        if(active&&!calibration&&!preview){
            campActive=choice==CAMP;
            if(!campActive)endWatch("switched");
            if(campActive||wasCamp){
                quickOpen=false;show=!campActive;
                clearCorrections();hud.guide(null,true,false);
                if(campActive)stopSetFilm();
                else {songs.camp(false,0,0,0);songs.surf(false);}
                if(campActive)emberTideXR(emberTide);
                js("window.engine.campfire("+campActive+")");
            }
            worldXR(heard||campActive?choice:-1);
        }
        save();hud.invalidate();redraw();
    }
    private void start(boolean check,boolean listen){
        if(ambientOnly||!ageResolved||!foreground||!focused||active||pending||!ready||dead)return;
        if(!check||!usbCheck)clearCheck();
        fitResult=null;
        autoPending=false;screen=HOME;preview=listen;calibration=check;note="";
        if(!check&&!listen)resumeAfterSetup=false;
        if(!preview&&checkSelfPermission(Manifest.permission.RECORD_AUDIO)!=PackageManager.PERMISSION_GRANTED){
            pending=true;redraw();requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO},MIC);return;
        }
        campActive=!preview&&!calibration&&worldChoice==CAMP;
        active=true;stopping=false;show=!campActive;grant=false;heard=false;quickOpen=!campActive;micLost=false;
        if(campActive)emberTideXR(emberTide);
        worldXR(campActive?CAMP:-1);
        stopSetFilm();lastFilmSerial=0;
        clearCorrections();
        phaseGuide.reset();phaseCaption="";
        campRound=1;campCount=0;campPhase="breathing";campPhaseTime=0;campEstimated=false;
        hud.clearTrace();hud.guide(null,!preview,calibration);
        songs.select(phones);
        songs.allow(preview||(sound&&!calibration));
        songs.surf(campActive);
        if(!preview)micPolicy.start();
        top=preview?"Deep Waves":"Listening to the room…";
        sub=preview?"Preview   ·   Pinch to close":"Breathe naturally   ·   No setup needed";
        redraw();js("window.engine."+(preview?"preview":"start")+"("+options()+")");
    }
    @Override public void onRequestPermissionsResult(int code,String[] p,int[] result){
        super.onRequestPermissionsResult(code,p,result);
        if(ambientOnly||!ageResolved)return;
        if(code==NEARBY&&!dead&&nearbyPending){
            nearbyPending=false;nearbyDenied=!nearbyGranted();
            if(nearbyDenied)heartAction=0;
            resumeHeart();redraw();return;
        }
        if(code!=MIC||dead||!pending)return;
        pending=false;
        grant=result.length>0&&result[0]==PackageManager.PERMISSION_GRANTED;
        if(grant){grantedAt=SystemClock.elapsedRealtime();resumeGrant();}
        else {cancelCheck();calibration=false;note="Mic off   ·   Allow access in app permissions or hold for waves";}
        redraw();
    }
    private void resumeGrant(){
        if(grant&&foreground&&focused){
            grant=false;
            if(SystemClock.elapsedRealtime()-grantedAt<8000)start(calibration,false);
            else {cancelCheck();calibration=false;redraw();}
        }
    }
    private void stop(){
        stop(false);
    }
    private void stop(boolean interrupted){
        if(!active||stopping)return;
        endWatch(interrupted?"paused":"ended");
        stopSetFilm();
        worldXR(-1);
        if(calibration)cancelCheck();
        if(interrupted&&!preview&&!calibration)autoPending=true;
        songs.allow(false);micPolicy.stop();
        clearCorrections();
        stopping=true;screen=HOME;redraw();js(interrupted?"window.engine.pause()":"window.engine.stop()");
    }
    private void act(String action,float x,float y){
        if(ambientOnly||!ageResolved||!foreground||!focused||!ready||pending||nearbyPending||grant||stopping)return;
        // The press marks the start of the breath, even before the sound.
        // Release is still reserved for ordinary menu selections.
        if(SessionInput.correctionAction(action)){
            if(campActive&&screen==HOME&&Math.abs(x)<1.15f&&Math.abs(y)<1.45f)
                fireTrace.mark();
            if(screen==HOME&&active&&targets&&canCorrect){
                int hit=SessionInput.correction(x,y);
                if(hit!=SessionInput.CORRECTION_NONE)
                    js("window.engine.correct('"+(hit==SessionInput.CORRECTION_IN?"in":"out")+"')");
            }
            return;
        }
        long now=SystemClock.elapsedRealtime();if(now-lastPress<240)return;lastPress=now;
        if(screen==SKIES){
            if(skies.exit(action,x,y,now))finishSkies();
            return;
        }
        if(screen==CHECK_INTRO){
            if(action.equals("hold")){lake();return;}
            usbCheck=true;
            checkSnapshot="{\"state\":\"ready\"}";
            checkExpires=now+12000;
            start(true,false);return;
        }
        if(screen==CHECK_RESULT){lake();return;}
        if(preview){stop();return;}
        if(calibration){
            if(SessionInput.intentional(action,x,y))stop();
            return;
        }
        if(screen==HOME&&active&&campActive&&SessionInput.campTools(action,x,y)){
            screen=TOOLS;clearCorrections();note="";hud.invalidate();redraw();return;
        }
        if(screen==HOME&&active&&campActive&&"hold".equals(action))return;
        // Off-target releases never hide the controls.
        if(screen==HOME&&active&&"pinch".equals(action))return;
        // Long-holding the Mouth check row while idle clears only the learned
        // tap examples. It does not erase session history or formal tuning.
        if(screen==TOOLS&&!active&&"hold".equals(action)){
            int reset=hud.hit(x,y);
            if(reset==4){
                long nowReset=SystemClock.elapsedRealtime();
                if(resetArmedAt>0&&nowReset-resetArmedAt<5000){
                    resetArmedAt=0;resetStatus="Clearing tap examples…";
                    engine.evaluateJavascript("window.engine.resetCorrections()",value->{
                        if(dead||screen!=TOOLS||active)return;
                        resetStatus="true".equals(value)?"Tap learning cleared   ·   History and mic check kept":
                            "Could not clear tap learning";
                        redraw();
                    });
                }else{
                    resetArmedAt=nowReset;resetStatus="Hold the mic check again within 5 seconds to clear tap learning";
                    ui.postDelayed(()->{
                        if(dead||resetArmedAt!=nowReset)return;
                        resetArmedAt=0;resetStatus="";
                        if(screen==TOOLS&&!active)redraw();
                    },5000);
                }
                hud.invalidate();redraw();return;
            }
        }
        resetArmedAt=0;resetStatus="";
        if(action.equals("tap")&&screen==HOME&&(!active||(!calibration&&quickOpen&&show))){
            int hit=Hud.quickHit(x,y);
            if(hit==Hud.CAMPFIRE){
                chooseWorld(CAMP);
                if(!active)start(false,false);
                return;
            }
            if(hit==Hud.CONNECT){setup(BAND);return;}
            if(hit==Hud.OPTIONS){
                if(active&&heard){screen=TOOLS;clearCorrections();hud.invalidate();redraw();}
                else setup(TOOLS);
                return;
            }
        }
        if(action.equals("hold")){
            if(screen==HOME&&!SessionInput.intentional(action,x,y))return;
            if(screen==PICK){bandTap(0);return;}
            if(screen==HOME&&!calibration&&active&&!heard&&!campActive){setup(TOOLS);return;}
            if(screen!=HOME){lake();return;}
            screen=TOOLS;clearCorrections();note="";hud.invalidate();redraw();return;
        }
        if(screen==CHART){
            int result=chart.tap(x,y);
            if(result==SessionChart.DONE){
                if(afterEnd)lake();
                else {screen=TOOLS;redraw();}
            }else if(result>=0)loadChart(result);
            else redraw();
            return;
        }
        if(screen==LOG||screen==REPORT){screen=TOOLS;redraw();return;}
        if(screen==HOME){
            if(!active){start(false,false);return;}
            return;
        }
        if(screen==TOOLS&&campActive&&active&&!calibration&&Hud.campSoundHit(x,y)){
            sound=!sound;
            songs.allow(sound);
            js("window.engine.fireSound("+sound+")");
            save();hud.invalidate();redraw();return;
        }
        int i=hud.hit(x,y);if(i<0)return;
        if(screen==WORLDS){
            if(i==0){screen=TOOLS;redraw();return;}
            if(i>=1&&i<=WORLDS_LABEL.length){chooseWorld(i-1);return;}
            save();hud.invalidate();redraw();return;
        }
        if(screen==BAND||screen==PICK){bandTap(i);return;}
        if(screen==MIX){
            if(i==0)sound=!sound;
            if(i==1)phones=!phones;
            if(i==2){reverse(single||!reversed());single=false;}
            if(i==3)single=!single;
            if(i==4){start(false,true);return;}
            if(i==5)screen=TOOLS;
            if(i==6)toggleGuide();
            if(i==7)mixedCheck=!mixedCheck;
        }else if(i==0){lake();return;}
        else if(i==1){
            if(active){
                if(heard){savedForChart=false;afterStop=CHART;}
                stop();
            }else startSkies(false);
            return;
        }
        else if(i==2)display=(display+1)%DISPLAYS.length;
        else if(active){
            if(i==3){centerXR();screen=HOME;}
            if(i==4){
                if(campActive){
                    if(!campTracker){campTracker=true;captions=true;phaseGuide.reset();}
                    else if(captions)captions=false;
                    else campTracker=false;
                    phaseCaption="";
                    prefs.edit().putBoolean("phaseCaptions",captions).apply();
                } else show=!show;
                prefs.edit().putBoolean("campTracker",campTracker).apply();
                screen=HOME;
            }
            if(i==5)screen=WORLDS;
            if(i==6){setup(BAND);return;}
            if(i==7){setup(TOOLS);return;}
        }else{
            if(i==3)screen=MIX;
            if(i==4){start(true,false);return;}
            if(i==5){screen=LOG;history=new String[0];js("window.engine.history("+useDeviceClock()+")");}
            if(i==6){setup(BAND);return;}
            if(i==7){afterEnd=false;loadChart(0);return;}
        }
        save();hud.invalidate();redraw();
    }
    private void toggleGuide(){
        guide=!guide;show=true;
        if(active)js("window.engine.guide("+guide+")");
    }
    public void onXrEvent(String name,String detail,float x,float y){
        ui.post(()->{
            if(dead||isFinishing())return;
            switch(name){
                case "focus":
                    focused=true;Log.i(TAG,"XR focused");updateAmbientAudio();resumeHeart();resumeGrant();redraw();startWhenWorn();break;
                case "blur":
                    if(skies.running())finishSkies();
                    if(screen==CHECK_RESULT)clearCheck();
                    focused=false;updateAmbientAudio();suspendHeart();stop(true);break;
                case "ready":
                    Log.i(TAG,"Startup "+detail+" "+(SystemClock.elapsedRealtime()-openedAt)+" ms");
                    if(!active)animateXR(.45f,0,.24f,0,0,0,0,0);
                    redraw();startWhenWorn();break;
                case "pinch":
                    if(ambientOnly)return;
                    // Corrections have already been handled on press.
                    if(screen==HOME&&active&&!preview&&!calibration)
                        act(quickOpen&&!heard?"tap":"pinch",x,y);
                    else if(screen!=HOME||!active||preview||quickOpen&&!heard&&!calibration)act("tap",x,y);
                    break;
                case "down":case "tap":case "hold":
                    if(!ambientOnly)act(name,x,y);
                    break;
                case "end":if(skies.running())finishSkies();if(screen==CHECK_RESULT)clearCheck();focused=false;updateAmbientAudio();suspendHeart();stop(true);break;
                case "finished":finish();break;
                case "error":failed("OpenXR: "+detail);break;
            }
        });
    }
    @Override public void onBackPressed(){
        if(ambientOnly){finish();return;}
        if(skies.running()){finishSkies();return;}
        if(screen==PICK){bandTap(0);return;}
        if(screen!=HOME){lake();}
        else if(active)stop();
        else finish();
    }
    @Override public void onResume(){
        super.onResume();foreground=true;
        if(engine!=null)engine.onResume();
        if(started)foregroundXR(true);
        updateAmbientAudio();
        ui.removeCallbacks(clockTick);clockTick.run();
        resumeHeart();resumeGrant();startWhenWorn();
    }
    @Override public void onPause(){
        ui.removeCallbacks(ambientTick);
        if(skies.running())finishSkies();
        if(screen==CHECK_RESULT)clearCheck();
        if(!active&&!pending&&!grant&&screen==HOME)autoPending=true;
        foreground=false;suspendHeart();stop(true);
        updateAmbientAudio();
        ui.removeCallbacks(wakeCheck);
        ui.removeCallbacks(clockTick);
        if(started)foregroundXR(false);
        super.onPause();
    }
    @Override public void onDestroy(){
        dead=true;
        endWatch("closed");fireTrace.clear();
        ui.removeCallbacks(ambientTick);
        if(ageAccess!=null)ageAccess.close();
        stopSetFilm();
        stopSkies();
        clearCheck();
        ui.removeCallbacksAndMessages(null);
        if(heart!=null)heart.close();
        if(songs!=null)songs.close();
        if(film!=null)film.close();
        if(micPolicy!=null)micPolicy.stop();
        if(started)stopXR();
        if(engine!=null){
            engine.removeJavascriptInterface("Direct");
            if(engine.getParent() instanceof ViewGroup)((ViewGroup)engine.getParent()).removeView(engine);
            engine.destroy();engine=null;
        }
        super.onDestroy();
    }
}
