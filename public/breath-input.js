(function (root, factory) {
  'use strict';
  var api = factory();
  if (typeof module === 'object' && module.exports) module.exports = api;
  if (root) root.StillfieldBreathInput = api;
}(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  var DEFAULTS = {
    calibrationMs: 700,
    calibrationMinSamples: 12,
    noisyRms: .18,
    attackFloor: .0015,
    attackRatio: 1.9,
    releaseRatio: 1.35,
    refractoryMs: 650,
    live: false
  };

  function number(value, fallback) {
    return typeof value === 'number' && isFinite(value) ? value : fallback;
  }

  function clamp(value, low, high) {
    return Math.max(low, Math.min(high, value));
  }

  function closePromise(result) {
    return result && typeof result.catch === 'function' ? result.catch(function () {}) : result;
  }

  function median(values) {
    if (!values.length) return 0;
    var sorted = values.slice().sort(function (a, b) { return a - b; });
    var middle = Math.floor(sorted.length / 2);
    return sorted.length % 2 ? sorted[middle] : (sorted[middle - 1] + sorted[middle]) / 2;
  }

  function percentile(values, fraction) {
    if (!values.length) return 0;
    var sorted = values.slice().sort(function (a, b) { return a - b; });
    var index = Math.max(0, Math.min(sorted.length - 1, Math.floor((sorted.length - 1) * fraction)));
    return sorted[index];
  }

  /* The detector consumes only one RMS level at a time. It never retains a
     waveform or raw microphone sample. This makes the same detector testable
     with a synthetic envelope and usable behind an AnalyserNode. */
  function createDetector(options) {
    options = Object.assign({}, DEFAULTS, options || {});
    var live = options.live === true;
    var calibrationMs = Math.max(100, number(options.calibrationMs, DEFAULTS.calibrationMs));
    var minSamples = Math.max(4, Math.floor(number(options.calibrationMinSamples, DEFAULTS.calibrationMinSamples)));
    var noisyRms = clamp(number(options.noisyRms, DEFAULTS.noisyRms), .03, .8);
    var samples = [], startedAt = null, state = 'calibrating', floor = 0, lastLevel = 0, lastDetected = false;
    var armed = true, lastEventAt = -Infinity, spread=0, aboveSince=null, lastSampleAt=null, stuckSince=null, stuckMin=Infinity, quietRecovery=0;
    let quietBase=0,quietSince=0;
    function threshold() {
      return Math.max(floor + options.attackFloor, floor * options.attackRatio, floor + 5*spread);
    }

    function finishCalibration(now, force) {
      if (state !== 'calibrating' || startedAt === null) return;
      if (!force && (samples.length < minSamples || now - startedAt < calibrationMs)) return;
      // The lower quintile prevents one loud first breath from becoming the
      // room floor. Legacy mode keeps the original median calibration.
      // Android can deliver digital zeros while the microphone opens. They
      // don't represent the room. Including them can put the room above the
      // attack threshold, welding an entire set into one long sound.
      const audible=live?samples.filter(x=>x>1e-6):samples;
      if(live&&options.mouth&&!force&&audible.length<4&&now-startedAt<calibrationMs+450)return;
      const room=live&&audible.length>=4?audible:samples;
      floor = live ? percentile(room, .2) : median(room);
      var deviations = room.filter(function (level) { return level <= floor + Math.max(.002, floor * .6); })
        .map(function (level) { return Math.abs(level - floor); });
      spread = live ? percentile(deviations, .5) : median(samples.map(level => Math.abs(level-floor)));
      state = floor >= noisyRms ? 'noisy' : 'ready';
      samples.length = 0;
    }

    function sample(level, nowMs) {
      var now = number(nowMs, 0), amplitude = clamp(number(level, 0), 0, 1);
      lastLevel = amplitude;
      lastDetected = false;
      if (startedAt === null) startedAt = now;
      if (state === 'calibrating') {
        samples.push(amplitude);
        finishCalibration(now);
        return false;
      }
      if (state === 'noisy') {
        // A first loud breath can occupy the calibration window. Three quiet
        // samples provide enough evidence to retry without asking for a restart.
        if (live && amplitude < Math.max(.002, floor * .35)) quietRecovery += 1;
        else quietRecovery = 0;
        if (live && quietRecovery >= 3) {
          state = 'ready'; floor = amplitude; spread = 0; quietRecovery = 0;
        } else return false;
      }
      if (state !== 'ready') return false;
      var attack = threshold();
      // Exact zeros on a live track can be a noise gate. They can re-arm
      // detection but must not erase the room floor learned before the gap.
      if(live&&amplitude<=1e-6){
        quietRecovery=0;stuckSince=null;stuckMin=Infinity;
        lastSampleAt=now;
      }
      if ((options.adaptive || live) && !(live && amplitude<=1e-6)) {
        // The room changes during a session. Follow it slowly while quiet, and
        // if the level has sat above the line longer than any breath, treat
        // the quietest of that stretch as the new room.
        var step = lastSampleAt === null ? 0 : clamp((now - lastSampleAt) / 1000, 0, .25);
        // A slow ramp used to raise the deviation estimate faster than
        // the breath itself. Learn ordinary room variation only near the
        // baseline. Rebase a persistent change after the usual timeout.
        var roomLimit=live?Math.min(attack,floor+Math.max(options.attackFloor*.42,spread*2.7,floor*.20)):attack;
        if (amplitude < roomLimit) {
          // A filter rings down for several frames when the microphone gate
          // closes. Treating that falling tail as the new room level can
          // merge the release and the first sound of the next set. Rebase
          // only on a stable, connected stretch of quieter room sound.
          if (live && amplitude > 0 && amplitude < floor * .35) {
            if(!quietRecovery || (options.direct && (amplitude<quietBase*.6 ||
                amplitude>quietBase*1.65 || step>.1))){
              quietBase=amplitude;quietSince=now;quietRecovery=0;
            }
            quietRecovery++;
          }else quietRecovery=0;
          if(quietRecovery>=3 && (!options.direct || now-quietSince>=100)){
            floor=amplitude;spread=0;quietRecovery=0;
          }
          floor += (amplitude - floor) * Math.min(1, step / 8);
          spread += (Math.abs(amplitude - floor) - spread) * Math.min(1, step / (live ? 1.5 : 8));
          stuckSince = null; stuckMin = Infinity;
        }
        else {
          quietRecovery=0;
          if (stuckSince === null) stuckSince = now;
          stuckMin = Math.min(stuckMin, amplitude);
          if (now - stuckSince > 15000) { floor = stuckMin; stuckSince = null; stuckMin = Infinity; }
        }
        lastSampleAt = now;
        attack = threshold();
      }
      var release = Math.min(attack*.9,Math.max(floor+(.32*(attack-floor)), floor * options.releaseRatio));
      if (!armed) {
        if (amplitude <= release) armed = true;
        return false;
      }
      if (amplitude < attack) { aboveSince=null; return false; }
      if (aboveSince===null) aboveSince=now;
      if (now-aboveSince>=number(options.minOnMs,0) && now - lastEventAt >= number(options.refractoryMs, DEFAULTS.refractoryMs)) {
        armed = false;
        aboveSince=null;
        lastEventAt = now;
        lastDetected = true;
        return true;
      }
      return false;
    }

    return {
      sample: sample,
      poll: sample,
      status: function () { return state; },
      noiseFloor: function () { return floor; },
      thresholds: function () {
        var attack = threshold();
        return {on: attack, off: Math.min(attack*.9,Math.max(floor+(.32*(attack-floor)), floor * options.releaseRatio))};
      },
      finishCalibration: function (nowMs) { finishCalibration(number(nowMs, 0), true); },
      signal: function () {
        var attack = threshold();
        return {strength: state === 'ready' ? clamp((lastLevel - floor) / Math.max(.001, attack * 2 - floor), 0, 1) : 0,
          detected:lastDetected, status:state};
      },
      level: function () { return this.signal().strength; },
      reset: function () { samples.length = 0; startedAt = null; state = 'calibrating'; floor = 0; lastLevel = 0; lastDetected = false; armed = true; lastEventAt = -Infinity; spread = 0; aboveSince = null; lastSampleAt = null; stuckSince = null; stuckMin = Infinity; quietRecovery = 0; }
    };
  }

  // Voiced syllables repeat with the pitch period. Breath noise typically
  // lacks that repetition. Work on the filtered 1024-sample analyser window
  // before the low and high band reads reuse it. Keep no audio between calls.
  function createVoiceGuard(rate) {
    const stride=Math.max(1,Math.floor(rate/11000));
    const first=Math.max(1,Math.floor(rate/420/stride))*stride;
    let until=-Infinity,checked=-Infinity,prior=-Infinity;
    function inspect(samples,level,off,ms){
      if(ms<checked||ms-checked>550){checked=until=prior=-Infinity;}
      if(level>Math.max(.0001,off*.8)&&ms-checked>=16){
        checked=ms;
        const n=samples.length,limit=Math.min(n*.63,rate/78);
        let best=0,period=first;
        for(let lag=first;lag<=limit;lag+=stride){
          let xx=0,yy=0,xy=0;
          for(let i=lag;i<n;i+=stride){
            const x=samples[i],y=samples[i-lag];
            xx+=x*x;yy+=y*y;xy+=x*y;
          }
          if(xy>0&&xy*xy>best*xx*yy){best=xy*xy/(xx*yy);period=lag;}
          if(best>.96*.96)break;
        }
        // A single correlated patch is common in band-limited breath
        // noise. Look for repeated voiced windows. Only a nearly periodic
        // signal can trigger the mask on its own.
        // Remove the dominant resonance with a fitted second difference.
        // A whistly breath often has one strong pitch over random airflow.
        // Speech also repeats in the residual at the same lag.
        let repeats=false;
        if(best>.5*.5){
          let sum=0,power=0;
          // Cross-period fit keeps broadband noise from biasing the
          // resonance estimate toward zero.
          for(let i=period+stride;i<n-stride;i+=stride){
            const j=i-period;
            sum+=samples[j]*(samples[i-stride]+samples[i+stride])+
              samples[i]*(samples[j-stride]+samples[j+stride]);
            power+=2*samples[i]*samples[j];
          }
          const a=clamp(sum/Math.max(1e-14,power),-2,2);
          let xx=0,yy=0,xy=0;
          for(let i=period+stride;i<n-stride;i+=stride){
            const j=i-period;
            const x=samples[i-stride]+samples[i+stride]-a*samples[i];
            const y=samples[j-stride]+samples[j+stride]-a*samples[j];
            xx+=x*x;yy+=y*y;xy+=x*y;
          }
          // Long lags have fewer independent samples in this window.
          const threshold=period>n*.4 ? .44 : .36;
          repeats=xy>0&&xy*xy>threshold*threshold*xx*yy;
        }
        if(repeats || best>.94*.94){
          if(ms-prior<=58 || best>.80*.80)until=ms+270;
          prior=ms;
        }else if(ms<until && best>.52*.52){
          // Allow a fading consonant to extend the mask briefly. It cannot
          // keep a subsequent tonal breath masked without new pitch evidence.
          until=Math.max(until,Math.min(prior+380,ms+270));
        }
      }
      return ms<until;
    }
    return {inspect,reset(){until=checked=prior=-Infinity;}};
  }

  function unavailable(reason) {
    return {
      poll: function () { return false; },
      status: function () { return 'unavailable'; },
      close: function () {},
      suspend: function () {},
      resume: function () {},
      signal: function () { return {strength:0, detected:false, status:'unavailable'}; },
      level: function () { return 0; },
      setPlayback: function () {},
      reason: reason || 'Microphone input is unavailable.'
    };
  }

  async function open(options) {
    options = options || {};
    var media = options.mediaDevices || (typeof navigator !== 'undefined' && navigator.mediaDevices);
    var getUserMedia = options.getUserMedia || (media && media.getUserMedia && media.getUserMedia.bind(media));
    var AudioContextCtor = options.AudioContext || (typeof window !== 'undefined' && (window.AudioContext || window.webkitAudioContext));
    if (typeof getUserMedia !== 'function' || !AudioContextCtor) return unavailable('Microphone permission or Web Audio is unavailable.');
    var abortSignal = options.signal;
    if (abortSignal && abortSignal.aborted) return unavailable('Microphone input was cancelled.');

    var live = options.live === true, headphones = options.headphones === true, mouth = options.mouth === true;
    var stream = null, context = null, source = null, analyser = null, guardedAnalyser = null, analyserLow = null, analyserHigh = null, interval = null, closed = false, ended = false;
    // Start mouth capture on the playback-guarded path. The host explicitly
    // selects the wide path after it reports that playback is quiet.
    var playback = mouth && live && !headphones, fireShield=false;
    var zeroSince = null, heardNonzero = false;
    let fireCheck=null,previousPass=0;
    const fireFloor=[];
    try {
      var timedOut = false, cancelled = false, permissionTimer;
      var request = Promise.resolve().then(function () {
        return getUserMedia({audio:{
          echoCancellation: live ? !headphones : false,
          noiseSuppression: false,
          autoGainControl: false
        }});
      });
      // A late permission result must not leave a microphone track alive after
      // the caller has already fallen back to manual pacing.
      request.then(function (lateStream) {
        if ((timedOut || cancelled) && lateStream && lateStream.getTracks) lateStream.getTracks().forEach(function (track) { track.stop(); });
      }, function () {});
      try {
        var abortPromise = abortSignal ? new Promise(function (_, reject) {
          abortSignal.addEventListener('abort', function () { cancelled = true; reject(new Error('Microphone input was cancelled.')); }, {once:true});
        }) : null;
        stream = await Promise.race([request, new Promise(function (_, reject) {
          permissionTimer = setTimeout(function () { timedOut = true; reject(new Error('Microphone permission timed out.')); }, Math.max(1000, number(options.permissionTimeoutMs, 8000)));
        }), abortPromise].filter(Boolean));
      } finally { clearTimeout(permissionTimer); }
      if (!stream || !stream.getTracks) return unavailable('Microphone permission was not granted.');
      context = new AudioContextCtor({latencyHint:'interactive'});
      if (context.resume) {
        var resumeResult = context.resume(), resumeTimer;
        if (resumeResult && typeof resumeResult.then === 'function') {
          try {
            await Promise.race([resumeResult, new Promise(function (_, reject) {
              resumeTimer = setTimeout(function () { reject(new Error('Web Audio could not resume.')); }, Math.max(300, number(options.audioTimeoutMs, 1600)));
            })]);
          } finally { clearTimeout(resumeTimer); }
        }
      }
      analyser = context.createAnalyser();
      analyser.fftSize = 1024;
      analyser.smoothingTimeConstant = .08;
      source = context.createMediaStreamSource(stream);
      if(context.createBiquadFilter){
        const high=context.createBiquadFilter(),low=context.createBiquadFilter();
        high.type='highpass';high.frequency.value=live && !headphones && !mouth ? 650 : 160;
        low.type='lowpass';low.frequency.value=mouth ? 3200 : 2800;
        // The live Quest layer uses only these three fixed pitches. Reject
        // their narrow bands in all mic features, including the direction
        // taps, without switching the mouth detector to the Serene filter.
        let input=source;
        if(options.direct && live && !headphones){
          // A second section rejects the close sidebands introduced by
          // attack/release and shimmer while retaining the wider breath band.
          for(const hz of [196,294,392,196,294,392]){
            const notch=context.createBiquadFilter();
            notch.type='notch';notch.frequency.value=hz;notch.Q.value=12;
            input.connect(notch);input=notch;
          }
        }
        input.connect(high);
        if(live&&!headphones && !mouth) {
          // A second section rolls off synthesized bass reaching the speakers.
          const guard=context.createBiquadFilter();guard.type='highpass';guard.frequency.value=610;
          high.connect(guard);
          let previous=guard;
          if(options.direct){
            // Same filter during calibration and live capture. Leave the low
            // rumble and high hiss taps below untouched for direction estimation.
            for(let i=0;i<3;i++){
              const section=context.createBiquadFilter();
              section.type='highpass';section.frequency.value=900;section.Q.value=-3.01;
              previous.connect(section);previous=section;
            }
          }
          previous.connect(low);
        }else high.connect(low);
        low.connect(analyser);
        if (live && !headphones && mouth) {
          // Keep the original guarded chain isolated from the wide mouth
          // chain. This permits smooth exhale energy through 160–3200 Hz
          // whenever playback is quiet without exposing speaker bass.
          const guardedHigh=context.createBiquadFilter(),guard=context.createBiquadFilter(),guardedLow=context.createBiquadFilter();
          guardedAnalyser=context.createAnalyser();
          guardedAnalyser.fftSize=1024;guardedAnalyser.smoothingTimeConstant=.08;
          guardedHigh.type='highpass';guardedHigh.frequency.value=650;
          guard.type='highpass';guard.frequency.value=610;
          guardedLow.type='lowpass';guardedLow.frequency.value=2800;
          input.connect(guardedHigh);guardedHigh.connect(guard);guard.connect(guardedLow);
          let previousGuard=guardedLow;
          for(let i=0;i<3;i++){
            const section=context.createBiquadFilter();
            section.type='highpass';section.frequency.value=900;section.Q.value=-3.01;
            previousGuard.connect(section);previousGuard=section;
          }
          previousGuard.connect(guardedAnalyser);
        }
        // The campfire speaker mix has a broad spectral gap. A witness
        // inside that gap can reject isolated pops without filtering the
        // wide-band features used by the personal mouth classifier.
        if(options.direct && live && !headphones){
          let check=guardedAnalyser||low;
          for(let n=0;n<4;n++){
            const bp=context.createBiquadFilter();
            bp.type='bandpass';bp.frequency.value=1630;bp.Q.value=1.55;
            check.connect(bp);check=bp;
          }
          fireCheck=context.createAnalyser();
          fireCheck.fftSize=1024;check.connect(fireCheck);
        }
        // Two side bands, used only to tell an inhale from an exhale: rumble
        // under the breath band (air blown on the microphone) and hiss above it.
        const rumble=context.createBiquadFilter(),hiss=context.createBiquadFilter();
        rumble.type='lowpass';rumble.frequency.value=mouth ? 600 : 120;
        hiss.type='highpass';hiss.frequency.value=mouth ? 1800 : 3200;
        analyserLow=context.createAnalyser();analyserHigh=context.createAnalyser();
        analyserLow.fftSize=analyserHigh.fftSize=1024;
        analyserLow.smoothingTimeConstant=analyserHigh.smoothingTimeConstant=.08;
        input.connect(rumble);rumble.connect(analyserLow);
        input.connect(hiss);hiss.connect(analyserHigh);
      } else source.connect(analyser);
      stream.getTracks().forEach(function (track) {
        if (track.addEventListener) track.addEventListener('ended', function () {
          ended = true;
        });
      });
      var now = options.now || function () { return (typeof performance !== 'undefined' ? performance.now() : Date.now()); };
      var data = new Float32Array(analyser.fftSize);
      const voice=live&&Number.isFinite(context.sampleRate)&&context.sampleRate>=8000?
        createVoiceGuard(context.sampleRate):null;
      // Short, normalized spectral envelopes separate changes in sound
      // colour from overall gain. Keep neither FFT bins nor PCM in history.
      const fft=live&&options.spectrum&&analyser.getFloatFrequencyData&&context.sampleRate?
        new Float32Array(analyser.frequencyBinCount):null;
      const edges=(mouth?[180,420,710,1100,1650,2450,4400]:[480,720,1050,1500,2150,3200,5500])
        .map(hz=>Math.max(1,Math.round(hz*analyser.fftSize/context.sampleRate)));
      let spectral=null,lastSpectrum=-Infinity;
      function spectrum(t){
        if(!fft)return null;
        if(t>=lastSpectrum&&t-lastSpectrum<30)return spectral;
        // Keep calibrated direction features on their original analyser.
        // Campfire only uses the guarded signal to qualify audible motion.
        lastSpectrum=t;activeAnalyser().getFloatFrequencyData(fft);
        const shape=[];
        for(let band=1;band<edges.length;band++){
          let power=0;
          for(let k=edges[band-1];k<Math.min(edges[band],fft.length);k++)
            if(Number.isFinite(fft[k]))power+=10**(fft[k]/10);
          shape.push(10*Math.log10(Math.max(1e-14,power/Math.max(1,edges[band]-edges[band-1]))));
        }
        const center=shape.reduce((a,b)=>a+b)/shape.length;
        return spectral=shape.map(v=>clamp(v-center,-36,36));
      }
      const newDetector=()=>createDetector(Object.assign({minOnMs:live ? 45 : 85,adaptive:true},options));
      const wideDetector=newDetector(),guardedDetector=guardedAnalyser?newDetector():null;
      var detector=guardedDetector||wideDetector;
      function rms(node) {
        node.getFloatTimeDomainData(data);
        var sum = 0;
        for (var i = 0; i < data.length; i += 1) sum += data[i] * data[i];
        return Math.sqrt(sum / data.length);
      }
      function interruption() {
        if (closed || ended || context?.state === 'closed') return 'ended';
        if (context && (context.state === 'suspended'||context.state === 'interrupted')) return 'suspended';
        var tracks = stream && stream.getTracks ? stream.getTracks() : [];
        if (tracks.some(track=>track?.readyState==='ended') || (live&&!tracks.length)) return 'ended';
        if (live && tracks.some(track=>track&&(track.muted||track.enabled===false))) return 'muted';
        return null;
      }
      function lifecycleStatus() {
        return interruption()?'unavailable':detector.status();
      }
      function activeAnalyser() { return playback && guardedAnalyser ? guardedAnalyser : analyser; }
      function level() {
        var value = rms(activeAnalyser()), stamp = now();
        if (live) {
          if (value > 1e-6) { heardNonzero = true; zeroSince = null; }
          else if (heardNonzero && zeroSince===null) zeroSince=stamp;
        }
        return value;
      }
      var calibration = new Promise(function (resolve) {
        var started = now();
        var timeout = setTimeout(function () {
          wideDetector.finishCalibration(now());guardedDetector?.finishCalibration(now());
          resolve();
        }, Math.max(1600, number(options.calibrationTimeoutMs, 2600)));
        interval = setInterval(function () {
          const stamp=now();
          const current=level();
          wideDetector.poll(guardedDetector?rms(analyser):current,stamp);
          if(guardedDetector)guardedDetector.poll(current,stamp);
          if(fireCheck)fireFloor.push(rms(fireCheck));
          if ((wideDetector.status() !== 'calibrating' && !(live&&wideDetector.status()==='noisy')) || stamp - started > Math.max(1600, number(options.calibrationTimeoutMs, 2600))) {
            wideDetector.finishCalibration(stamp);guardedDetector?.finishCalibration(stamp);
            clearTimeout(timeout); resolve();
          }
        }, 20);
      });
      var calibrationAbort = abortSignal ? new Promise(function (_, reject) {
        abortSignal.addEventListener('abort', function () { reject(new Error('Microphone input was cancelled.')); }, {once:true});
      }) : null;
      await Promise.race([calibration, calibrationAbort].filter(Boolean));
      if (interval) { clearInterval(interval); interval = null; }
      const roomCheck=fireFloor.length?percentile(fireFloor,.2):0;
      const checkGate=Math.max(.000069,roomCheck+.000045,roomCheck*1.35);
      // The middle-band check must last longer than an isolated tick.
      // Read the wide analyser last to leave the correct data for speech.
      function checkedLevel(){
        if(!fireShield)return level();
        const check=rms(fireCheck);
        const pass=clamp((check-checkGate)/.000052,0,1);
        const strength=Math.min(previousPass,pass);
        previousPass=pass;
        const wide=level(),floor=wideDetector.noiseFloor();
        return Math.min(wide,floor+strength*Math.max(0,wide-floor));
      }
      var handle = {
        poll: function (nowMs) {
          if (lifecycleStatus() === 'unavailable' || !analyser) return false;
          return detector.poll(checkedLevel(), number(nowMs, now()));
        },
        // One reading for the breath segmenter: the breath band with its
        // thresholds, plus the rumble and hiss bands.
        frame: function (nowMs) {
          if (!analyser) return null;
          var reason = interruption();
          if (reason) {
            zeroSince=null;previousPass=0;voice?.reset();
            return {level:0, on:Infinity, off:Infinity, onset:false,
              low:null, high:null, rustle:0, status:'unavailable',reason:reason};
          }
          var mid = checkedLevel(), status = detector.status();
          const stamp=number(nowMs,now());
          const threshold=detector.thresholds();
          const rawMid=mid;
          const interference=!!voice?.inspect(data,rawMid,threshold.off,stamp);
          // This is a one-frame, normalized visual hint for the fire only.
          // The raw level is never returned, retained, counted or traced.
          const voiceEnergy=Math.max(0,rawMid-threshold.off);
          const rustle=interference && Number.isFinite(voiceEnergy)
            ? voiceEnergy/(voiceEnergy+Math.max(.005,3*(threshold.on-threshold.off)))
            : 0;
          if(interference)mid=0;
          var onset = detector.poll(mid,stamp), lines = threshold;
          return {level:mid,on:lines.on,off:lines.off,onset,interference,shape:interference?null:spectrum(stamp),
            ambient:detector.noiseFloor(),wide:mouth&&activeAnalyser()===analyser,
            digitalQuiet:zeroSince!==null&&now()-zeroSince>=1200,
            low: analyserLow ? rms(analyserLow) : null, high: analyserHigh ? rms(analyserHigh) : null,
            rustle,status:status};
        },
        status: lifecycleStatus,
        signal: function () {
          var value = detector.signal(), status = lifecycleStatus();
          if (status === 'unavailable') { value.strength = 0; value.detected = false; value.status = status; }
          return value;
        },
        level: function () { return this.signal().strength; },
        noiseFloor: ()=>detector.noiseFloor(),
        suspend: function () { if (context && context.suspend) return closePromise(context.suspend()); },
        resume: function () { if (context && context.resume) return closePromise(context.resume()); },
        setPlayback: function (enabled,fire) {
          const shield=enabled===true&&fire===true&&!!fireCheck;
          const next=enabled===true&&!shield&&!!guardedAnalyser;
          if(next===playback&&shield===fireShield)return;
          playback=next;fireShield=shield;previousPass=0;detector=next?guardedDetector:wideDetector;
          lastSpectrum=-Infinity;spectral=null;voice?.reset();
        },
        close: function () {
          if (closed) return;
          closed = true;
          if (interval) clearInterval(interval);
          if (source && source.disconnect) source.disconnect();
          if (stream && stream.getTracks) stream.getTracks().forEach(function (track) { track.stop(); });
          if (context && context.close) closePromise(context.close());
        }
      };
      return handle;
    } catch (error) {
      if (interval) clearInterval(interval);
      if (source && source.disconnect) source.disconnect();
      if (stream && stream.getTracks) stream.getTracks().forEach(function (track) { track.stop(); });
      if (context && context.close) closePromise(context.close());
      return unavailable(error && error.message || 'Microphone input is unavailable.');
    }
  }

  return {open: open, createDetector: createDetector, createVoiceGuard, defaults: Object.assign({}, DEFAULTS)};
}));
