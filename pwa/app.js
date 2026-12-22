(() => {
  'use strict';

  const canvas = document.getElementById('lcd');
  const ctx = canvas.getContext('2d', { alpha: false });
  const micBanner = document.getElementById('micBanner');
  const dismissRotate = document.getElementById('dismissRotate');

  const LOGICAL_W = 320;
  const LOGICAL_H = 240;

  // ── Service Worker registration (offline PWA) ──
  if ('serviceWorker' in navigator) {
    window.addEventListener('load', () => {
      navigator.serviceWorker.register('./sw.js', { scope: './' }).catch(() => {});
    });
  }

  dismissRotate.addEventListener('click', () => {
    document.body.classList.add('allow-portrait');
  });

  // ── HiDPI / Retina Canvas Sizing (capped at 2x so iOS WebKit GPU never stalls) ──
  let scaleX = 1, scaleY = 1, lastCssW = 0, lastCssH = 0;
  function resizeCanvas() {
    const rect = canvas.getBoundingClientRect();
    if (rect.width < 10 || rect.height < 10) return;
    if (Math.abs(rect.width - lastCssW) < 1 && Math.abs(rect.height - lastCssH) < 1) return;
    lastCssW = rect.width;
    lastCssH = rect.height;
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    const pw = Math.max(320, Math.round(rect.width * dpr));
    const ph = Math.max(240, Math.round(rect.height * dpr));
    if (canvas.width !== pw || canvas.height !== ph) {
      canvas.width = pw;
      canvas.height = ph;
    }
    scaleX = canvas.width / LOGICAL_W;
    scaleY = canvas.height / LOGICAL_H;
  }
  window.addEventListener('resize', resizeCanvas);
  window.addEventListener('orientationchange', () => setTimeout(resizeCanvas, 150));
  resizeCanvas();

  // ── Time Signatures & Constants ──
  const TIME_SIGS = [
    { num: 2,  den: 4, label: '2/4',  desc: 'Marsch',     group: 0, sec: 0, pat: '2'  },
    { num: 3,  den: 4, label: '3/4',  desc: 'Walzer',     group: 0, sec: 0, pat: '3'  },
    { num: 4,  den: 4, label: '4/4',  desc: 'Standard',   group: 0, sec: 0, pat: '4'  },
    { num: 6,  den: 8, label: '6/8',  desc: '6er-Takt',   group: 3, sec: 4, pat: '6'  },
    { num: 5,  den: 4, label: '5/4',  desc: '3 + 2',      group: 3, sec: 4, pat: '5'  },
    { num: 7,  den: 8, label: '7/8',  desc: '2+2+3',      group: 0, sec: 5, pat: '7'  },
    { num: 9,  den: 8, label: '9/8',  desc: '3 x 3',      group: 3, sec: 4, pat: '9'  },
    { num: 12, den: 8, label: '12/8', desc: '4 x 3',      group: 3, sec: 7, pat: '12' },
    { num: 2,  den: 2, label: '2/2',  desc: 'Alla breve', group: 0, sec: 0, pat: '2'  },
    { num: 1,  den: 4, label: '1/4',  desc: 'Puls',       group: 0, sec: 0, pat: '1'  },
  ];
  const KIT_NAMES     = ['Holzblock', 'Schlagzeug', 'Klick'];
  const VOL_NAMES     = ['Leise', 'Mittel', 'Laut'];
  const NOTE_NAMES_DE  = ['C','C#','D','D#','E','F','F#','G','G#','A','A#','H'];
  const NOTE_NAMES_SOL = ['Do','Do#','Re','Re#','Mi','Fa','Fa#','Sol','Sol#','La','La#','Si'];
  const NOTE_SYS_NAMES = ['C D E H', 'Do Re Mi'];
  function noteName(idx) {
    const i = ((idx % 12) + 12) % 12;
    return cfg.noteSys === 1 ? NOTE_NAMES_SOL[i] : NOTE_NAMES_DE[i];
  }

  const STORE_KEY = 'takt_pwa_cfg_v1';
  const cfg = {
    bpm: 100,
    tsIdx: 2,
    soundOn: true,
    accentOn: true,
    viewMode: 0,    // 0 = Schlagzeuger, 1 = Dirigent
    soundKit: 0,    // 0 = Holzblock, 1 = Schlagzeug, 2 = Klick
    volume: 2,      // 0..2
    showGuide: true,
    keepAwake: true,
    a4Hz: 440,
    tunerView: 1,   // 0 = Nadel, 1 = Einweiser
    noteSys: 0,     // 0 = Deutsch (C D E H), 1 = Do Re Mi
  };

  function loadCfg() {
    try {
      const raw = localStorage.getItem(STORE_KEY);
      if (!raw) return;
      const obj = JSON.parse(raw);
      if (typeof obj.bpm === 'number') cfg.bpm = Math.max(30, Math.min(240, Math.round(obj.bpm)));
      if (typeof obj.tsIdx === 'number') cfg.tsIdx = Math.max(0, Math.min(TIME_SIGS.length - 1, obj.tsIdx));
      if (typeof obj.soundOn === 'boolean') cfg.soundOn = obj.soundOn;
      if (typeof obj.accentOn === 'boolean') cfg.accentOn = obj.accentOn;
      if (obj.viewMode === 0 || obj.viewMode === 1) cfg.viewMode = obj.viewMode;
      if (obj.soundKit >= 0 && obj.soundKit <= 2) cfg.soundKit = obj.soundKit;
      if (obj.volume >= 0 && obj.volume <= 2) cfg.volume = obj.volume;
      if (typeof obj.showGuide === 'boolean') cfg.showGuide = obj.showGuide;
      if (typeof obj.keepAwake === 'boolean') cfg.keepAwake = obj.keepAwake;
      if (typeof obj.a4Hz === 'number') cfg.a4Hz = Math.max(430, Math.min(450, Math.round(obj.a4Hz)));
      if (obj.tunerView === 0 || obj.tunerView === 1) cfg.tunerView = obj.tunerView;
      if (obj.noteSys === 0 || obj.noteSys === 1) cfg.noteSys = obj.noteSys;
    } catch (_) {}
  }
  function saveCfg() {
    try { localStorage.setItem(STORE_KEY, JSON.stringify(cfg)); } catch (_) {}
  }
  loadCfg();

  // ── Screen Wake Lock ──
  let wakeLock = null;
  async function updateWakeLock() {
    const want = cfg.keepAwake && (running || uiScreen === 3);
    if (!('wakeLock' in navigator)) return;
    try {
      if (want && !wakeLock) {
        wakeLock = await navigator.wakeLock.request('screen');
        wakeLock.addEventListener('release', () => { wakeLock = null; });
      } else if (!want && wakeLock) {
        await wakeLock.release();
        wakeLock = null;
      }
    } catch (_) {}
  }
  document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'visible') {
      resizeCanvas();
      updateWakeLock();
      if (actx && actx.state !== 'running') actx.resume().catch(() => {});
      if (running && actx) {
        // Resync beat clock cleanly after iOS backgrounding (prevents freeze/catchup storm)
        nextAudioTime = actx.currentTime + 0.04;
        beatQueue.length = 0;
      }
      if (uiScreen === 3 && !tunerRefTone && !micActive) {
        startMic();
      }
    }
  });

  // ── App State ──
  let uiScreen = 0; // 0 = MAIN, 1 = TIMESIG, 2 = SETTINGS, 3 = TUNER
  let running = false;
  let curBeat = 0;
  let tapFlashUntil = 0;
  let tapTimes = [];
  let bpmHoldDir = 0, bpmHoldStart = 0, bpmHoldLast = 0;

  // Web Audio Lookahead Scheduler State
  let actx = null;
  let schedTimer = null;
  let nextAudioTime = 0;
  let nextSchedBeat = 0;
  const beatQueue = []; // { beat, time } for visual sync
  let visBeatTime = 0;
  let visNextTime = 0;

  // Tuner State
  let tunerRefTone = false;
  let refOsc = null, refGain = null;
  let micStream = null, micSource = null, micAnalyser = null, micSilentGain = null, micBuf = null;
  let micActive = false, micStarting = false, micError = '';
  const tunerHist = [0, 0, 0];
  let tunerHistIdx = 0, tunerLastMidi = -1, tunerLastLockMs = 0;
  let tunerState = { active: false, inTune: false, freqHz: 0, cents: 0, level: 0, noteIdx: 9, octave: 4 };

  const trail = [];
  const TRAIL_LEN = 22;

  // ── Web Audio Engine (iOS Safari & Android Chrome hardened) ──
  function ensureAudio() {
    if (!actx) {
      const AC = window.AudioContext || window.webkitAudioContext;
      actx = new AC();
      actx.onstatechange = () => {
        if (actx && actx.state === 'interrupted') {
          actx.resume().catch(() => {});
        }
      };
    }
    if (actx.state !== 'running') {
      actx.resume().catch(() => {});
    }
  }

  function scheduleBeatAudio(atTime, isAccent) {
    if (!cfg.soundOn || !actx) return;
    const vol = [0.24, 0.54, 0.90][cfg.volume];

    if (cfg.soundKit === 0) {
      // Woodblock
      const f0 = isAccent ? 1480 : 920;
      const g = actx.createGain();
      g.gain.setValueAtTime(0.001, atTime);
      g.gain.linearRampToValueAtTime(vol * (isAccent ? 1.0 : 0.78), atTime + 0.0015);
      g.gain.exponentialRampToValueAtTime(0.001, atTime + (isAccent ? 0.06 : 0.05));
      g.connect(actx.destination);

      const o1 = actx.createOscillator();
      o1.type = 'sine'; o1.frequency.setValueAtTime(f0, atTime);
      o1.connect(g); o1.start(atTime); o1.stop(atTime + 0.065);

      const o2 = actx.createOscillator();
      const g2 = actx.createGain();
      g2.gain.setValueAtTime(vol * 0.28, atTime);
      g2.gain.exponentialRampToValueAtTime(0.001, atTime + 0.025);
      o2.type = 'sine'; o2.frequency.setValueAtTime(f0 * 2.76, atTime);
      o2.connect(g2); g2.connect(actx.destination);
      o2.start(atTime); o2.stop(atTime + 0.03);
    } else if (cfg.soundKit === 1) {
      // Drums: Beat 1 = Punchy Tom/Kick, Other = Snare
      if (isAccent) {
        const o = actx.createOscillator();
        const g = actx.createGain();
        o.type = 'sine';
        o.frequency.setValueAtTime(290, atTime);
        o.frequency.exponentialRampToValueAtTime(110, atTime + 0.06);
        g.gain.setValueAtTime(0.001, atTime);
        g.gain.linearRampToValueAtTime(vol * 1.05, atTime + 0.002);
        g.gain.exponentialRampToValueAtTime(0.001, atTime + 0.14);
        o.connect(g); g.connect(actx.destination);
        o.start(atTime); o.stop(atTime + 0.15);
      } else {
        const o = actx.createOscillator();
        const g = actx.createGain();
        o.type = 'triangle';
        o.frequency.setValueAtTime(410, atTime);
        o.frequency.exponentialRampToValueAtTime(220, atTime + 0.04);
        g.gain.setValueAtTime(vol * 0.55, atTime);
        g.gain.exponentialRampToValueAtTime(0.001, atTime + 0.065);
        o.connect(g); g.connect(actx.destination);
        o.start(atTime); o.stop(atTime + 0.07);

        const len = Math.floor(actx.sampleRate * 0.07);
        const buf = actx.createBuffer(1, len, actx.sampleRate);
        const ch = buf.getChannelData(0);
        for (let i = 0; i < len; i++) ch[i] = (Math.random() * 2 - 1) * Math.exp(-i / (actx.sampleRate * 0.022));
        const ns = actx.createBufferSource(); ns.buffer = buf;
        const ng = actx.createGain(); ng.gain.setValueAtTime(vol * 0.52, atTime);
        ns.connect(ng); ng.connect(actx.destination);
        ns.start(atTime);
      }
    } else {
      // Digital click
      const o = actx.createOscillator();
      const g = actx.createGain();
      o.type = 'square';
      o.frequency.setValueAtTime(isAccent ? 1760 : 1047, atTime);
      g.gain.setValueAtTime(vol * (isAccent ? 0.5 : 0.36), atTime);
      g.gain.exponentialRampToValueAtTime(0.001, atTime + 0.022);
      o.connect(g); g.connect(actx.destination);
      o.start(atTime); o.stop(atTime + 0.025);
    }
  }

  function playUiClick() {
    if (!cfg.soundOn || running) return;
    ensureAudio();
    const t = actx.currentTime;
    const o = actx.createOscillator();
    const g = actx.createGain();
    o.type = 'sine'; o.frequency.setValueAtTime(1850, t);
    g.gain.setValueAtTime(0.11, t);
    g.gain.exponentialRampToValueAtTime(0.001, t + 0.012);
    o.connect(g); g.connect(actx.destination);
    o.start(t); o.stop(t + 0.015);
  }

  function schedulerTick() {
    if (!running || !actx) return;
    if (actx.state !== 'running') {
      actx.resume().catch(() => {});
      return;
    }
    const now = actx.currentTime;
    const iv = 60.0 / cfg.bpm;
    // Guard against stale clock after iOS background / permission popup (prevents oscillator storm & freeze!)
    if (nextAudioTime < now - 0.15) {
      nextAudioTime = now + 0.02;
      beatQueue.length = 0;
    }
    const ts = TIME_SIGS[cfg.tsIdx];
    let guard = 0;
    while (nextAudioTime < now + 0.09 && guard < 4) {
      const b = nextSchedBeat % ts.num;
      scheduleBeatAudio(nextAudioTime, b === 0 && cfg.accentOn);
      beatQueue.push({ beat: b, time: nextAudioTime, next: nextAudioTime + iv });
      nextAudioTime += iv;
      nextSchedBeat = (b + 1) % ts.num;
      guard++;
    }
    if (beatQueue.length > 16) beatQueue.splice(0, beatQueue.length - 8);
  }

  function startMetro() {
    ensureAudio();
    running = true;
    curBeat = 0;
    trail.length = 0;
    beatQueue.length = 0;
    const t0 = actx.currentTime + 0.02;
    nextAudioTime = t0;
    nextSchedBeat = 0;
    visBeatTime = t0;
    visNextTime = t0 + 60.0 / cfg.bpm;
    schedulerTick();
    if (schedTimer) clearInterval(schedTimer);
    schedTimer = setInterval(schedulerTick, 25);
    updateWakeLock();
  }

  function stopMetro() {
    running = false;
    curBeat = 0;
    beatQueue.length = 0;
    if (schedTimer) { clearInterval(schedTimer); schedTimer = null; }
    updateWakeLock();
  }

  function toggleMetro() {
    if (running) stopMetro(); else startMetro();
  }

  function setBpm(v) {
    v = Math.max(30, Math.min(240, Math.round(v)));
    if (v === cfg.bpm) return;
    cfg.bpm = v;
    saveCfg();
  }

  function handleTap(now) {
    if (tapTimes.length && now - tapTimes[tapTimes.length - 1] > 2200) tapTimes = [];
    tapTimes.push(now);
    if (tapTimes.length > 4) tapTimes.shift();
    if (tapTimes.length >= 2) {
      const avg = (tapTimes[tapTimes.length - 1] - tapTimes[0]) / (tapTimes.length - 1);
      if (avg >= 200 && avg <= 2200) setBpm(60000 / avg);
    }
    tapFlashUntil = now + 180;
    playUiClick();
  }

  // ── Tuner Reference Sine & Real Smartphone Microphone (YIN Pitch Detector) ──
  function setRefTone(on) {
    tunerRefTone = on;
    if (on) {
      stopMic();
      ensureAudio();
      if (!refOsc) {
        refOsc = actx.createOscillator();
        refGain = actx.createGain();
        refOsc.type = 'sine';
        refOsc.frequency.setValueAtTime(cfg.a4Hz, actx.currentTime);
        refGain.gain.setValueAtTime(0.001, actx.currentTime);
        refGain.gain.linearRampToValueAtTime(0.28, actx.currentTime + 0.03);
        refOsc.connect(refGain); refGain.connect(actx.destination);
        refOsc.start();
      }
      micBanner.classList.add('hidden');
    } else {
      if (refOsc) {
        const now = actx.currentTime;
        refGain.gain.cancelScheduledValues(now);
        refGain.gain.linearRampToValueAtTime(0.0001, now + 0.03);
        const old = refOsc; refOsc = null; refGain = null;
        setTimeout(() => { try { old.stop(); } catch (_) {} }, 45);
      }
      if (uiScreen === 3) startMic();
    }
  }

  async function startMic() {
    if (micActive || micStarting || tunerRefTone) return;
    if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) {
      micError = 'HTTPS erforderlich für Mikrofon';
      micBanner.textContent = micError;
      micBanner.classList.remove('hidden');
      return;
    }
    micStarting = true;
    try {
      ensureAudio();
      let stream;
      try {
        stream = await navigator.mediaDevices.getUserMedia({
          audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false }
        });
      } catch (_) {
        // Fallback for iOS versions that reject strict audio constraints
        stream = await navigator.mediaDevices.getUserMedia({ audio: true });
      }
      if (uiScreen !== 3 || tunerRefTone) {
        stream.getTracks().forEach((t) => t.stop());
        micStarting = false;
        return;
      }
      // Re-resume AudioContext AFTER iOS mic permission prompt (WebKit often suspends/interrupts it!)
      ensureAudio();
      if (actx.state !== 'running') {
        try { await actx.resume(); } catch (_) {}
      }
      micStream = stream;
      micSource = actx.createMediaStreamSource(micStream);
      micAnalyser = actx.createAnalyser();
      micAnalyser.fftSize = 4096;
      micAnalyser.smoothingTimeConstant = 0;
      // CRITICAL iOS WebKit fix: AnalyserNode MUST connect to destination (via 0-gain)
      // or Safari optimizes it out and getFloatTimeDomainData() returns all zeros!
      micSilentGain = actx.createGain();
      micSilentGain.gain.value = 0;
      micSource.connect(micAnalyser);
      micAnalyser.connect(micSilentGain);
      micSilentGain.connect(actx.destination);

      micBuf = new Float32Array(micAnalyser.fftSize);
      micActive = true;
      micError = '';
      micBanner.classList.add('hidden');
    } catch (e) {
      micActive = false;
      micError = 'Mikrofon freigeben — hier tippen';
      micBanner.textContent = micError;
      micBanner.classList.remove('hidden');
    } finally {
      micStarting = false;
    }
  }

  function stopMic() {
    micActive = false;
    micStarting = false;
    try { if (micSource) micSource.disconnect(); } catch (_) {}
    try { if (micAnalyser) micAnalyser.disconnect(); } catch (_) {}
    try { if (micSilentGain) micSilentGain.disconnect(); } catch (_) {}
    micSource = null;
    micAnalyser = null;
    micSilentGain = null;
    if (micStream) {
      micStream.getTracks().forEach((t) => t.stop());
      micStream = null;
    }
    micBanner.classList.add('hidden');
  }

  micBanner.addEventListener('click', () => { startMic(); });

  function enterTuner() {
    if (running) stopMetro();
    tunerRefTone = false;
    tunerState = { active: false, inTune: false, freqHz: 0, cents: 0, level: 0, noteIdx: 9, octave: 4 };
    tunerHist[0] = tunerHist[1] = tunerHist[2] = 0;
    tunerLastMidi = -1;
    uiScreen = 3;
    updateWakeLock();
    startMic();
  }

  function leaveTuner() {
    setRefTone(false);
    stopMic();
    uiScreen = 0;
    updateWakeLock();
  }

  function median3(a, b, c) {
    if (a > b) { const t = a; a = b; b = t; }
    if (b > c) { const t = b; b = c; c = t; }
    if (a > b) { const t = a; a = b; b = t; }
    return b;
  }

  // Decimate 44.1/48 kHz -> ~11-12 kHz (4x boxcar) + YIN CMNDF + parabolic interpolation
  const decBuf = new Float32Array(1024);
  const yinD   = new Float32Array(256);

  function detectPitchMobile(raw, sr) {
    const step = 4;
    const effSr = sr / step;
    const n = Math.min(1024, Math.floor(raw.length / step));
    let mean = 0;
    for (let i = 0; i < n; i++) {
      const k = i * step;
      const v = 0.25 * (raw[k] + raw[k + 1] + raw[k + 2] + raw[k + 3]);
      decBuf[i] = v;
      mean += v;
    }
    mean /= n;
    let ssq = 0;
    for (let i = 0; i < n; i++) {
      const ac = decBuf[i] - mean;
      decBuf[i] = ac;
      ssq += ac * ac;
    }
    const rms = Math.sqrt(ssq / n);
    if (rms < 0.0025) return { freq: 0, rms };

    const W = 384;
    const minLag = Math.max(8, Math.floor(effSr / 1480));
    const maxLag = Math.min(240, n - W - 2);
    yinD[0] = 1;
    let rsum = 0;
    for (let tau = 1; tau <= maxLag; tau++) {
      let sum = 0;
      for (let j = 0; j < W; j++) {
        const diff = decBuf[j] - decBuf[j + tau];
        sum += diff * diff;
      }
      rsum += sum;
      yinD[tau] = rsum > 1e-9 ? (sum * tau) / rsum : 1;
    }

    let best = -1;
    for (let tau = minLag; tau < maxLag; tau++) {
      if (yinD[tau] < 0.14) {
        while (tau + 1 < maxLag && yinD[tau + 1] < yinD[tau]) tau++;
        best = tau;
        break;
      }
    }
    if (best < 0) {
      let minV = 0.22;
      for (let tau = minLag; tau < maxLag; tau++) {
        if (yinD[tau] < minV && yinD[tau] <= yinD[tau - 1] && yinD[tau] <= yinD[tau + 1]) {
          minV = yinD[tau]; best = tau;
        }
      }
    }
    if (best < minLag || best >= maxLag) return { freq: 0, rms };

    const s0 = yinD[best - 1], s1 = yinD[best], s2 = yinD[best + 1];
    const den = 2 * (s0 - 2 * s1 + s2);
    const shift = Math.abs(den) > 1e-9 ? Math.max(-0.5, Math.min(0.5, (s0 - s2) / den)) : 0;
    return { freq: effSr / (best + shift), rms };
  }

  let lastTunerEval = 0;
  function updateTuner(now) {
    if (tunerRefTone || !micActive || !micAnalyser || !actx) {
      tunerState.level *= 0.85;
      return;
    }
    if (actx.state !== 'running') {
      actx.resume().catch(() => {});
    }
    if (now - lastTunerEval < 55) return;
    lastTunerEval = now;

    micAnalyser.getFloatTimeDomainData(micBuf);
    const { freq, rms } = detectPitchMobile(micBuf, actx.sampleRate);
    const lvl = Math.min(1, Math.max(0, (rms - 0.001) / 0.075));
    tunerState.level = tunerState.level * 0.55 + lvl * 0.45;

    if (freq >= 52 && freq <= 1480) {
      tunerHist[tunerHistIdx] = freq;
      tunerHistIdx = (tunerHistIdx + 1) % 3;
      const medF = (tunerHist[0] > 0 && tunerHist[1] > 0 && tunerHist[2] > 0)
        ? median3(tunerHist[0], tunerHist[1], tunerHist[2]) : freq;

      if (!tunerState.active || Math.abs(medF - tunerState.freqHz) / Math.max(1, tunerState.freqHz) > 0.06) {
        tunerState.freqHz = medF;
      } else {
        tunerState.freqHz = tunerState.freqHz * 0.65 + medF * 0.35;
      }

      const midiF = 69 + 12 * Math.log2(tunerState.freqHz / cfg.a4Hz);
      const midi = Math.round(midiF);
      const cts = Math.max(-50, Math.min(50, (midiF - midi) * 100));
      if (midi !== tunerLastMidi) {
        tunerState.cents = cts;
        tunerLastMidi = midi;
      } else {
        tunerState.cents = tunerState.cents * 0.68 + cts * 0.32;
      }
      tunerState.active = true;
      tunerState.inTune = Math.abs(tunerState.cents) <= 4.0;
      tunerState.noteIdx = ((midi % 12) + 12) % 12;
      tunerState.octave = Math.floor(midi / 12) - 1;
      tunerLastLockMs = now;
    } else if (tunerState.active && (now - tunerLastLockMs > 700)) {
      tunerState.active = false;
      tunerState.inTune = false;
      tunerLastMidi = -1;
      tunerHist[0] = tunerHist[1] = tunerHist[2] = 0;
    }
  }

  // ── Geometry & 3D Pole-Vector IK (identical to ESP32 firmware!) ──
  const CONDUCT_SHAPES = {
    '1':  { ictus: [[86,126]], apex: [[86,34]] },
    '2':  { ictus: [[86,126],[82,98]], apex: [[54,92],[86,34]] },
    '3':  { ictus: [[86,126],[36,114],[86,94]], apex: [[58,92],[62,82],[86,34]] },
    '4':  { ictus: [[86,126],[134,114],[36,112],[86,94]], apex: [[112,94],[86,86],[62,80],[86,34]] },
    '5':  { ictus: [[86,126],[112,118],[136,112],[38,112],[86,94]], apex: [[100,98],[125,94],[86,86],[62,80],[86,34]] },
    '6':  { ictus: [[86,126],[112,118],[138,112],[56,116],[34,104],[86,92]], apex: [[100,98],[126,94],[96,86],[44,90],[60,78],[86,34]] },
    '7':  { ictus: [[86,126],[112,118],[138,112],[60,116],[36,104],[58,92],[86,90]], apex: [[100,98],[126,94],[96,86],[48,92],[46,82],[72,76],[86,34]] },
    '9':  { ictus: [[86,126],[82,118],[76,112],[48,116],[34,108],[48,96],[76,90],[86,82],[86,72]],
            apex:  [[84,106],[79,102],[62,94],[40,96],[40,88],[64,80],[82,74],[86,64],[86,32]] },
    '12': { ictus: [[86,126],[94,120],[104,116],[118,116],[130,112],[138,104],[64,114],[46,110],[36,102],[72,92],[84,84],[86,74]],
            apex:  [[90,108],[99,104],[112,98],[125,100],[135,94],[100,84],[54,96],[40,90],[54,80],[78,76],[86,64],[86,32]] }
  };

  function lerp(a, b, t) { return a + (b - a) * t; }
  function smoothstep(e0, e1, x) {
    const t = Math.max(0, Math.min(1, (x - e0) / (e1 - e0)));
    return t * t * (3 - 2 * t);
  }

  function evalConduct(sh, beatIdx, phase) {
    const n = sh.ictus.length;
    const i = beatIdx % n, j = (i + 1) % n;
    const p0 = sh.ictus[i], p1 = sh.apex[i], p2 = sh.ictus[j];
    if (phase < 0.5) {
      const k = phase / 0.5;
      return [lerp(p0[0], p1[0], smoothstep(0, 1, k)), lerp(p0[1], p1[1], 1 - (1 - k) * (1 - k))];
    } else {
      const k = (phase - 0.5) / 0.5;
      return [lerp(p1[0], p2[0], smoothstep(0, 1, k)), lerp(p1[1], p2[1], k * k)];
    }
  }

  function solveArm3D(sx, sy, wx, wy, wz, l1, l2, px, py, pz) {
    let dx = wx - sx, dy = wy - sy, dz = wz;
    let d = Math.hypot(dx, dy, dz);
    const minD = Math.abs(l1 - l2) + 2;
    const maxD = l1 + l2 - 0.8;
    if (d < minD) d = minD;
    if (d > maxD) { const s = maxD / d; dx *= s; dy *= s; dz *= s; d = maxD; }
    const ux = dx / d, uy = dy / d, uz = dz / d;
    const a = (l1 * l1 - l2 * l2 + d * d) / (2 * d);
    const h = Math.sqrt(Math.max(0, l1 * l1 - a * a));
    const dot = px * ux + py * uy + pz * uz;
    let rx = px - dot * ux, ry = py - dot * uy, rz = pz - dot * uz;
    let rlen = Math.hypot(rx, ry, rz);
    if (rlen < 0.001) { rx = 0; ry = 1; rz = 0; rlen = 1; }
    rx /= rlen; ry /= rlen; rz /= rlen;
    return [sx + ux * a + rx * h, sy + uy * a + ry * h];
  }

  function tempoItalian(bpm) {
    if (bpm < 45) return 'Grave';
    if (bpm < 60) return 'Largo';
    if (bpm < 66) return 'Larghetto';
    if (bpm < 76) return 'Adagio';
    if (bpm < 92) return 'Andante';
    if (bpm < 108) return 'Moderato';
    if (bpm < 120) return 'Allegretto';
    if (bpm < 156) return 'Allegro';
    if (bpm < 176) return 'Vivace';
    if (bpm < 200) return 'Presto';
    return 'Prestissimo';
  }

  function rrect(x, y, w, h, r, fill, stroke) {
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, r);
    if (fill) { ctx.fillStyle = fill; ctx.fill(); }
    if (stroke) { ctx.strokeStyle = stroke; ctx.lineWidth = 1; ctx.stroke(); }
  }

  function wideLine(x1, y1, x2, y2, w, col) {
    ctx.beginPath(); ctx.moveTo(x1, y1); ctx.lineTo(x2, y2);
    ctx.strokeStyle = col; ctx.lineWidth = w; ctx.lineCap = 'round'; ctx.stroke();
  }

  function drawChevronUp(cx, cy, w, col) {
    wideLine(cx - w, cy + w / 2, cx, cy - w / 2, 2.2, col);
    wideLine(cx, cy - w / 2, cx + w, cy + w / 2, 2.2, col);
  }
  function drawChevronDown(cx, cy, w, col) {
    wideLine(cx - w, cy - w / 2, cx, cy + w / 2, 2.2, col);
    wideLine(cx, cy + w / 2, cx + w, cy - w / 2, 2.2, col);
  }

  // ── Render: Metronome Stage (Drummer & Conductor) ──
  function drawStage(now, phase) {
    const sx = 4, sy = 30, sw = 204, sh = 168;
    const ts = TIME_SIGS[cfg.tsIdx];
    ctx.save();
    ctx.translate(sx, sy);
    ctx.beginPath(); ctx.roundRect(0, 0, sw, sh, 10); ctx.clip();
    rrect(0, 0, sw, sh, 10, '#141d30', '#304262');

    let spot = 'rgba(42, 62, 100, 0.22)';
    if (running && phase < 0.28) {
      const p = 1 - phase / 0.28;
      spot = (curBeat === 0 && cfg.accentOn)
        ? `rgba(251, 180, 36, ${(p * 0.22).toFixed(3)})`
        : `rgba(34, 211, 238, ${(p * 0.20).toFixed(3)})`;
    }
    ctx.beginPath(); ctx.arc(102, 72, 68, 0, Math.PI * 2); ctx.fillStyle = spot; ctx.fill();

    ctx.font = '10px sans-serif'; ctx.textBaseline = 'top';
    ctx.fillStyle = '#8495b0'; ctx.textAlign = 'left';
    ctx.fillText(tempoItalian(cfg.bpm), 9, 7);
    ctx.fillStyle = (running && curBeat === 0 && cfg.accentOn) ? '#fbb424' : '#8495b0';
    ctx.textAlign = 'right';
    ctx.fillText(running ? `${curBeat + 1}/${ts.num}` : ts.desc, sw - 9, 7);

    if (cfg.viewMode === 0) drawDrummer(now, phase, ts);
    else drawConductor(now, phase, ts);

    ctx.restore();
    rrect(sx, sy, sw, sh, 10, null, '#304262');
  }

  function drawDrummer(now, phase, ts) {
    ctx.fillStyle = '#1a1622'; ctx.fillRect(0, 138, 204, 30);
    ctx.fillStyle = '#304262'; ctx.fillRect(0, 138, 204, 1);

    const isOne = running && curBeat === 0;
    const isOther = running && curBeat > 0;
    const hit1 = (isOne && phase < 0.34) ? (1 - phase / 0.34) : 0;
    const hit2 = (isOther && phase < 0.34) ? (1 - phase / 0.34) : 0;
    const bounce1 = hit1 * hit1 * 3.5;
    const bounce2 = hit2 * hit2 * 3.0;

    const kr = 25 + hit1 * 2.2;
    ctx.beginPath(); ctx.arc(102, 134, kr, 0, Math.PI * 2);
    ctx.fillStyle = '#202638'; ctx.fill();
    ctx.strokeStyle = '#647491'; ctx.lineWidth = 1.5; ctx.stroke();
    ctx.beginPath(); ctx.arc(102, 134, kr - 5, 0, Math.PI * 2);
    ctx.fillStyle = '#161c2c'; ctx.fill();
    ctx.strokeStyle = (hit1 > 0.2 && cfg.accentOn) ? '#fbb424' : '#404e66'; ctx.stroke();

    const idleW = Math.sin((now % 2400) / 2400 * Math.PI * 2);
    const leanX = running ? (isOne ? -4.5 * (0.4 + 0.6 * hit1) : 3.5 * (0.4 + 0.6 * hit2)) : idleW * 1.5;
    const bobY = running ? (Math.sin(phase * Math.PI) * -3.5 + hit1 * 2.5 + hit2 * 1.8) : idleW * 1.5;
    const bodyX = 102 + leanX * 0.55, bodyY = 82 + bobY * 0.35;
    const headX = 102 + leanX, headY = 54 + bobY;

    ctx.fillStyle = '#4b566c'; ctx.fillRect(99, 116, 6, 34);
    rrect(bodyX - 15, bodyY - 6, 30, 38, 9, '#384e80', null);
    ctx.fillStyle = '#5270ac'; ctx.fillRect(bodyX - 4, bodyY - 4, 8, 30);

    ctx.fillStyle = '#f8ceaa'; ctx.fillRect(headX - 4, headY + 11, 8, 8);
    ctx.beginPath(); ctx.arc(headX, headY, 13, 0, Math.PI * 2); ctx.fill();

    ctx.beginPath(); ctx.arc(headX, headY - 1, 14, Math.PI * 1.05, Math.PI * 1.95);
    ctx.strokeStyle = '#323c52'; ctx.lineWidth = 2.5; ctx.stroke();
    const hpCol = (hit1 > 0.25 && cfg.accentOn) ? '#fbb424' : (hit2 > 0.25 ? '#22d3ee' : '#12586c');
    rrect(headX - 17, headY - 5, 5, 11, 2, hpCol, null);
    rrect(headX + 13, headY - 5, 5, 11, 2, hpCol, null);

    ctx.fillStyle = '#3a2a22';
    [[-4, -10, 5], [3, -11, 5], [8, -8, 4]].forEach(([dx, dy, r]) => {
      ctx.beginPath(); ctx.arc(headX + dx, headY + dy, r, 0, Math.PI * 2); ctx.fill();
    });

    const es = running ? (isOne ? -2 : 2) : 0;
    ctx.fillStyle = '#0a0f1c';
    ctx.beginPath(); ctx.arc(headX - 4 + es, headY - 1, 2, 0, Math.PI * 2); ctx.fill();
    ctx.beginPath(); ctx.arc(headX + 4 + es, headY - 1, 2, 0, Math.PI * 2); ctx.fill();
    ctx.fillStyle = '#fff';
    ctx.fillRect(headX - 5 + es, headY - 2, 1, 1);
    ctx.fillRect(headX + 3 + es, headY - 2, 1, 1);
    if (hit1 > 0.35) {
      ctx.beginPath(); ctx.arc(headX, headY + 6, 3, 0, Math.PI * 2);
      ctx.fillStyle = '#b43c3c'; ctx.fill();
    } else {
      ctx.beginPath(); ctx.arc(headX, headY + 3, 4, 0.2, Math.PI - 0.2);
      ctx.strokeStyle = '#914b41'; ctx.lineWidth = 1.4; ctx.stroke();
    }

    // Drum 1 (Beat 1 Accent)
    const d1x = 52, d1y = 114 + bounce1;
    const d1Shell = cfg.accentOn ? '#be3034' : '#8c6028';
    const d1Rim = cfg.accentOn ? '#fbb424' : '#f1f5f9';
    wideLine(d1x - 16, d1y + 30, d1x - 24, 158, 2.2, '#78869e');
    wideLine(d1x + 16, d1y + 30, d1x + 22, 158, 2.2, '#78869e');
    ctx.fillStyle = d1Shell; ctx.fillRect(d1x - 26, d1y, 52, 34);
    ctx.beginPath(); ctx.ellipse(d1x, d1y + 34, 26, 8, 0, 0, Math.PI * 2);
    ctx.fill(); ctx.strokeStyle = d1Rim; ctx.lineWidth = 1.3; ctx.stroke();
    [-20, -7, 7, 20].forEach((lx) => {
      ctx.fillStyle = '#dce2eb'; ctx.fillRect(d1x + lx, d1y + 6, 1, 26);
      ctx.fillStyle = d1Rim; ctx.fillRect(d1x + lx - 1, d1y + 16, 3, 5);
    });
    ctx.font = 'bold 13px sans-serif'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
    ctx.fillStyle = cfg.accentOn ? '#ffe082' : '#fff';
    ctx.fillText('1', d1x, d1y + 21);
    ctx.beginPath(); ctx.ellipse(d1x, d1y, 26, 10, 0, 0, Math.PI * 2);
    ctx.fillStyle = d1Rim; ctx.fill();
    ctx.beginPath(); ctx.ellipse(d1x, d1y, 23, 8, 0, 0, Math.PI * 2);
    ctx.fillStyle = hit1 > 0.05 ? (cfg.accentOn ? '#ffe89a' : '#a5f3fc') : '#ebe2cc'; ctx.fill();

    // Drum 2 (Beats 2..N Snare)
    const d2x = 152, d2y = 116 + bounce2;
    wideLine(d2x, d2y + 26, d2x, 150, 3, '#8290a8');
    wideLine(d2x, 148, d2x - 16, 159, 2.2, '#78869e');
    wideLine(d2x, 148, d2x + 16, 159, 2.2, '#78869e');
    ctx.fillStyle = '#186884'; ctx.fillRect(d2x - 23, d2y, 46, 24);
    ctx.beginPath(); ctx.ellipse(d2x, d2y + 24, 23, 7, 0, 0, Math.PI * 2);
    ctx.fill(); ctx.strokeStyle = '#22d3ee'; ctx.lineWidth = 1.3; ctx.stroke();
    [-17, -6, 6, 17].forEach((lx) => { ctx.fillStyle = '#d2e0ec'; ctx.fillRect(d2x + lx, d2y + 5, 1, 18); });
    ctx.beginPath(); ctx.ellipse(d2x, d2y, 23, 9, 0, 0, Math.PI * 2);
    ctx.fillStyle = '#22d3ee'; ctx.fill();
    ctx.beginPath(); ctx.ellipse(d2x, d2y, 20, 7, 0, 0, Math.PI * 2);
    ctx.fillStyle = hit2 > 0.05 ? '#a5f3fc' : '#d7e6f0'; ctx.fill();

    if (hit1 > 0.08) {
      const p = 1 - hit1;
      ctx.beginPath(); ctx.ellipse(d1x, d1y, 12 + p * 24, 4 + p * 10, 0, 0, Math.PI * 2);
      ctx.strokeStyle = cfg.accentOn ? '#fbb424' : '#22d3ee'; ctx.lineWidth = 1.5; ctx.stroke();
      for (let k = 0; k < 5; k++) {
        const a = -2.6 + k * 0.52, r0 = 12 + p * 12, r1 = r0 + 7 * hit1;
        wideLine(d1x + Math.cos(a) * r0, d1y - 4 + Math.sin(a) * r0, d1x + Math.cos(a) * r1, d1y - 4 + Math.sin(a) * r1, 1.3, '#ffe082');
      }
    }
    if (hit2 > 0.08) {
      const p = 1 - hit2;
      ctx.beginPath(); ctx.ellipse(d2x, d2y, 10 + p * 20, 4 + p * 8, 0, 0, Math.PI * 2);
      ctx.strokeStyle = '#22d3ee'; ctx.lineWidth = 1.5; ctx.stroke();
      for (let k = 0; k < 4; k++) {
        const a = -2.4 + k * 0.56, r0 = 10 + p * 10, r1 = r0 + 6 * hit2;
        wideLine(d2x + Math.cos(a) * r0, d2y - 4 + Math.sin(a) * r0, d2x + Math.cos(a) * r1, d2y - 4 + Math.sin(a) * r1, 1.3, '#a5f3fc');
      }
    }

    const nextBeat = (curBeat + 1) % ts.num;
    let lTipX = 56, lTipY = 86 + idleW * 2;
    if (running) {
      if (curBeat === 0 && phase < 0.36) {
        const r = smoothstep(0, 0.36, phase);
        lTipX = lerp(54, 60, r); lTipY = lerp(d1y - 1, 84, Math.pow(r, 0.65));
      } else if (nextBeat === 0 && phase >= 0.45) {
        if (phase < 0.84) {
          const u = smoothstep(0.45, 0.84, phase);
          lTipX = lerp(60, 44, u); lTipY = lerp(84, 52, u);
        } else {
          let u = (phase - 0.84) / 0.16; u = u * u;
          lTipX = lerp(44, 54, u); lTipY = lerp(52, d1y - 1, u);
        }
      } else {
        lTipX = 60; lTipY = 84 + Math.sin(phase * Math.PI) * -3;
      }
    }

    let rTipX = 148, rTipY = 86 - idleW * 2;
    if (running) {
      if (curBeat > 0 && phase < 0.34) {
        const r = smoothstep(0, 0.34, phase);
        rTipX = lerp(150, 144, r); rTipY = lerp(d2y - 1, 86, Math.pow(r, 0.65));
      } else if (nextBeat > 0 && phase >= 0.48) {
        if (phase < 0.85) {
          const u = smoothstep(0.48, 0.85, phase);
          rTipX = lerp(144, 158, u); rTipY = lerp(86, 60, u);
        } else {
          let u = (phase - 0.85) / 0.15; u = u * u;
          rTipX = lerp(158, 150, u); rTipY = lerp(60, d2y - 1, u);
        }
      } else {
        rTipX = 144; rTipY = 86 + Math.sin(phase * Math.PI) * -3;
      }
    }

    const lShX = bodyX - 14, lShY = bodyY + 1;
    const rShX = bodyX + 14, rShY = bodyY + 1;
    const lWrX = lerp(lShX - 4, lTipX, 0.42) + 8, lWrY = lerp(lShY + 18, lTipY, 0.48);
    const rWrX = lerp(rShX + 4, rTipX, 0.42) - 8, rWrY = lerp(rShY + 18, rTipY, 0.48);
    const [lElX, lElY] = solveArm3D(lShX, lShY, lWrX, lWrY, 10, 18, 18, -0.75, 0.65, -0.10);
    const [rElX, rElY] = solveArm3D(rShX, rShY, rWrX, rWrY, 10, 18, 18,  0.75, 0.65, -0.10);

    wideLine(lShX, lShY, lElX, lElY, 5.2, '#5270ac');
    wideLine(lElX, lElY, lWrX, lWrY, 4.4, '#f8ceaa');
    wideLine(lWrX + 3, lWrY + 2, lTipX, lTipY, 2.4, '#e4ba7a');
    ctx.beginPath(); ctx.arc(lTipX, lTipY, 2.2, 0, Math.PI * 2); ctx.fillStyle = '#fff'; ctx.fill();

    wideLine(rShX, rShY, rElX, rElY, 5.2, '#5270ac');
    wideLine(rElX, rElY, rWrX, rWrY, 4.4, '#f8ceaa');
    wideLine(rWrX - 3, rWrY + 2, rTipX, rTipY, 2.4, '#e4ba7a');
    ctx.beginPath(); ctx.arc(rTipX, rTipY, 2.2, 0, Math.PI * 2); ctx.fillStyle = '#fff'; ctx.fill();
  }

  function drawConductor(now, phase, ts) {
    const sh = CONDUCT_SHAPES[ts.pat];
    const n = sh.ictus.length;

    if (cfg.showGuide) {
      for (let b = 0; b < n; b++) {
        ctx.beginPath();
        for (let st = 0; st <= 16; st++) {
          const pt = evalConduct(sh, b, st / 16);
          if (st === 0) ctx.moveTo(pt[0], pt[1]); else ctx.lineTo(pt[0], pt[1]);
        }
        ctx.setLineDash([3, 3]);
        ctx.strokeStyle = (b === n - 1) ? 'rgba(251, 180, 36, 0.36)' : 'rgba(100, 130, 180, 0.28)';
        ctx.lineWidth = 1.2; ctx.stroke(); ctx.setLineDash([]);
      }
      for (let b = 0; b < n; b++) {
        const [ix, iy] = sh.ictus[b];
        const isCur = running && curBeat === b && phase < 0.35;
        ctx.beginPath(); ctx.arc(ix, iy, isCur ? 4 : 2.3, 0, Math.PI * 2);
        ctx.fillStyle = (b === 0) ? (isCur ? '#fbb424' : '#785c24') : (isCur ? '#22d3ee' : '#3a4e6e');
        ctx.fill();
        if (n <= 6 || b === 0 || (ts.sec && b + 1 === ts.sec)) {
          ctx.font = 'bold 9px sans-serif'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
          ctx.fillStyle = isCur ? '#f1f5f9' : '#526585';
          ctx.fillText(String(b + 1), ix, iy + (b === 0 ? 11 : -9));
        }
      }
    }

    const idleW = Math.sin((now % 2800) / 2800 * Math.PI * 2);
    let tip;
    if (running) {
      tip = evalConduct(sh, curBeat, phase);
      trail.push({ x: tip[0], y: tip[1], acc: curBeat === 0 && cfg.accentOn });
      if (trail.length > TRAIL_LEN) trail.shift();
    } else {
      tip = [86 + idleW * 3, 44 + Math.cos((now % 2800) / 2800 * Math.PI * 2) * 2.5];
    }

    const cx = 108;
    const headBob = (running && curBeat === 0 && phase < 0.3) ? (1 - phase / 0.3) * 3 : 0;
    const lean = running ? Math.max(-3, Math.min(3, (tip[0] - 86) * 0.035)) : 0;
    const hx = cx + lean, hy = 56 + headBob;

    rrect(cx + lean - 18, 75, 36, 74, 12, '#161a26', null);
    ctx.beginPath();
    ctx.moveTo(cx + lean - 7, 77); ctx.lineTo(cx + lean + 7, 77); ctx.lineTo(cx + lean, 103);
    ctx.fillStyle = '#f1f5f9'; ctx.fill();
    const bx = cx + lean, by = 79;
    ctx.beginPath();
    ctx.moveTo(bx - 6, by - 3); ctx.lineTo(bx - 6, by + 3); ctx.lineTo(bx, by);
    ctx.moveTo(bx + 6, by - 3); ctx.lineTo(bx + 6, by + 3); ctx.lineTo(bx, by);
    ctx.fillStyle = '#f8fafc'; ctx.fill();
    ctx.beginPath(); ctx.arc(bx, by, 1.5, 0, Math.PI * 2); ctx.fillStyle = '#fbb424'; ctx.fill();

    ctx.fillStyle = '#f6ceae'; ctx.fillRect(hx - 4, hy + 11, 8, 8);
    ctx.beginPath(); ctx.arc(hx, hy, 12, 0, Math.PI * 2); ctx.fill();
    ctx.fillStyle = '#bcc6d6';
    ctx.beginPath(); ctx.arc(hx - 10, hy - 3, 5, 0, Math.PI * 2); ctx.fill();
    ctx.beginPath(); ctx.arc(hx + 10, hy - 3, 5, 0, Math.PI * 2); ctx.fill();
    rrect(hx - 11, hy - 13, 22, 7, 3, '#bcc6d6', null);

    const lx = Math.max(-2, Math.min(2, (tip[0] - hx) / 28));
    const ly = Math.max(-1, Math.min(2, (tip[1] - hy) / 36));
    ctx.fillStyle = '#0a0f1c';
    ctx.beginPath(); ctx.arc(hx - 4 + lx, hy - 1 + ly, 1.6, 0, Math.PI * 2); ctx.fill();
    ctx.beginPath(); ctx.arc(hx + 4 + lx, hy - 1 + ly, 1.6, 0, Math.PI * 2); ctx.fill();
    ctx.fillStyle = '#965a50'; ctx.fillRect(hx - 3, hy + 5, 7, 1.2);

    const lShX = cx + lean + 16, lShY = 84;
    const lLift = running ? (Math.sin(phase * Math.PI) * 5 + (curBeat === 0 ? 6 : 0)) : idleW * 2;
    const lHX = lShX + 12 + (curBeat === 0 ? 2 : 0), lHY = 112 - lLift;
    const [lElX, lElY] = solveArm3D(lShX, lShY, lHX, lHY, 12, 22, 21, 0.70, 0.70, -0.15);
    wideLine(lShX, lShY, lElX, lElY, 5.4, '#283044');
    wideLine(lElX, lElY, lHX, lHY, 4.6, '#343e56');
    ctx.beginPath(); ctx.arc(lHX, lHY, 3, 0, Math.PI * 2); ctx.fillStyle = '#f6ceae'; ctx.fill();

    rrect(74, 146, 68, 20, 3, '#222a3c', null);
    ctx.fillStyle = '#dce0e8'; ctx.fillRect(79, 149, 27, 14);
    ctx.fillStyle = '#e4e8f0'; ctx.fillRect(110, 149, 27, 14);
    ctx.fillStyle = '#8c94a5';
    [152, 155, 158, 161].forEach((y) => { ctx.fillRect(82, y, 21, 1); ctx.fillRect(113, y, 21, 1); });

    if (running && trail.length > 1) {
      for (let k = 1; k < trail.length; k++) {
        const a = trail[k - 1], b = trail[k];
        if (Math.hypot(b.x - a.x, b.y - a.y) > 45) continue;
        const frac = k / trail.length;
        const col = b.acc
          ? `rgba(251, 180, 36, ${(frac * frac * 0.85).toFixed(3)})`
          : `rgba(34, 211, 238, ${(frac * frac * 0.85).toFixed(3)})`;
        wideLine(a.x, a.y, b.x, b.y, 1 + frac * 2.1, col);
      }
    }

    const rShX = cx + lean - 16, rShY = 84;
    const centerBias = 1 - Math.min(1, Math.abs(tip[0] - 86) / 45);
    let bDx = Math.max(-15, Math.min(15, (tip[0] - 86) * 0.28)) + 5 * centerBias;
    let bDy = Math.max(-21, Math.min(-8, -14 + (tip[1] - 96) * 0.13));
    const bLen = Math.hypot(bDx, bDy);
    if (bLen > 22) { bDx *= 22 / bLen; bDy *= 22 / bLen; }
    const rWrX = tip[0] - bDx, rWrY = tip[1] - bDy;
    const dist2D = Math.hypot(rWrX - rShX, rWrY - rShY);
    const rWrZ = Math.max(6, Math.min(22, 22 - dist2D * 0.32));
    const [rElX, rElY] = solveArm3D(rShX, rShY, rWrX, rWrY, rWrZ, 28, 28, -0.68, 0.72, -0.12);

    wideLine(rShX, rShY, rElX, rElY, 5.6, '#283044');
    ctx.beginPath(); ctx.arc(rElX, rElY, 2.8, 0, Math.PI * 2); ctx.fillStyle = '#283044'; ctx.fill();
    wideLine(rElX, rElY, rWrX, rWrY, 4.8, '#343e56');
    wideLine(lerp(rElX, rWrX, 0.86), lerp(rElY, rWrY, 0.86), rWrX, rWrY, 4.6, '#f1f5f9');
    ctx.beginPath(); ctx.arc(rWrX, rWrY, 3, 0, Math.PI * 2); ctx.fillStyle = '#f6ceae'; ctx.fill();

    wideLine(rWrX, rWrY, tip[0], tip[1], 2.0, '#f8fafc');
    wideLine(rWrX, rWrY, lerp(rWrX, tip[0], 0.22), lerp(rWrY, tip[1], 0.22), 3.0, '#cc985c');

    const b1 = running && curBeat === 0 && cfg.accentOn;
    if (running && phase < 0.28) {
      const fl = 1 - phase / 0.28;
      ctx.beginPath(); ctx.arc(tip[0], tip[1], 5 + (1 - fl) * 11, 0, Math.PI * 2);
      ctx.strokeStyle = b1 ? '#fbb424' : '#22d3ee'; ctx.lineWidth = 1.6; ctx.stroke();
      ctx.beginPath(); ctx.arc(tip[0], tip[1], 4, 0, Math.PI * 2);
      ctx.fillStyle = b1 ? '#ffe082' : '#a5f3fc'; ctx.fill();
    } else {
      ctx.beginPath(); ctx.arc(tip[0], tip[1], 3, 0, Math.PI * 2);
      ctx.fillStyle = b1 ? '#ffe082' : '#a5f3fc'; ctx.fill();
    }
  }

  // ── Render: Top Bar, Right Controls, Beat Dots ──
  function drawTopBar() {
    const isDrums = cfg.viewMode === 0;
    const pBg = isDrums ? '#22304c' : '#2e264a';
    const pBd = isDrums ? '#fbb424' : '#22d3ee';
    rrect(4, 2, 148, 24, 12, pBg, pBd);

    if (isDrums) {
      ctx.beginPath(); ctx.arc(19, 15, 5, 0, Math.PI * 2); ctx.fillStyle = '#ef4444'; ctx.fill();
      ctx.beginPath(); ctx.ellipse(19, 13, 5, 2, 0, 0, Math.PI * 2); ctx.strokeStyle = '#fbb424'; ctx.stroke();
      wideLine(14, 7, 20, 13, 1.2, '#fff'); wideLine(25, 7, 19, 13, 1.2, '#fff');
    } else {
      wideLine(13, 19, 24, 8, 1.8, '#fff');
      ctx.beginPath(); ctx.arc(24, 8, 2, 0, Math.PI * 2); ctx.fillStyle = '#a5f3fc'; ctx.fill();
    }
    ctx.font = 'bold 11px sans-serif'; ctx.textAlign = 'left'; ctx.textBaseline = 'middle';
    ctx.fillStyle = '#f1f5f9'; ctx.fillText(isDrums ? 'SCHLAGZEUG' : 'DIRIGENT', 31, 14);
    ctx.font = '9px sans-serif'; ctx.textAlign = 'right'; ctx.fillStyle = pBd;
    ctx.fillText('⇄', 145, 14);

    // TUNER pill (generous mobile hit target x=158..276)
    rrect(158, 2, 118, 24, 12, '#143038', '#10b981');
    ctx.strokeStyle = '#10b981'; ctx.lineWidth = 1.4;
    ctx.beginPath();
    ctx.moveTo(171, 7); ctx.lineTo(171, 14); ctx.lineTo(176, 14); ctx.lineTo(176, 7);
    ctx.moveTo(173.5, 14); ctx.lineTo(173.5, 20); ctx.stroke();
    ctx.font = 'bold 10.5px sans-serif'; ctx.textAlign = 'left'; ctx.fillStyle = '#f1f5f9';
    ctx.fillText('STIMMGERÄT', 184, 14);

    // Settings gear
    rrect(282, 2, 34, 24, 7, '#1e2c46', '#304262');
    ctx.font = '13px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = '#f1f5f9';
    ctx.fillText('⚙', 299, 15);
  }

  function drawControls(now) {
    const ts = TIME_SIGS[cfg.tsIdx];
    const tf = now < tapFlashUntil;

    rrect(212, 30, 104, 34, 8, '#141d30', tf ? '#fbb424' : '#304262');
    ctx.font = 'bold 23px sans-serif'; ctx.textAlign = 'right'; ctx.textBaseline = 'middle';
    ctx.fillStyle = '#f1f5f9'; ctx.fillText(String(cfg.bpm), 283, 48);
    ctx.font = '9px sans-serif'; ctx.textAlign = 'left'; ctx.fillStyle = '#8495b0';
    ctx.fillText('BPM', 287, 51);

    rrect(212, 67, 50, 28, 7, '#1e2c46', '#304262');
    ctx.fillStyle = '#f1f5f9'; ctx.fillRect(230, 80, 14, 3);
    rrect(266, 67, 50, 28, 7, '#1e2c46', '#304262');
    ctx.fillStyle = '#f1f5f9'; ctx.fillRect(284, 80, 14, 3); ctx.fillRect(289.5, 74, 3, 15);

    rrect(212, 99, 52, 30, 7, '#1a2a48', '#22d3ee');
    ctx.font = 'bold 13px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = '#a5f3fc';
    ctx.fillText(ts.label, 238, 114);

    rrect(268, 99, 48, 30, 7, tf ? '#734a0e' : '#1e2c46', tf ? '#fbb424' : '#304262');
    ctx.font = 'bold 12px sans-serif'; ctx.fillStyle = tf ? '#ffe082' : '#f1f5f9';
    ctx.fillText('TAP', 292, 114);

    rrect(212, 133, 52, 30, 7, cfg.soundOn ? '#0e6046' : '#38181e', cfg.soundOn ? '#10b981' : '#ef4444');
    ctx.font = 'bold 10px sans-serif'; ctx.fillStyle = cfg.soundOn ? '#f1f5f9' : '#94a3b8';
    ctx.fillText(cfg.soundOn ? '🔊 TON' : '🔇 AUS', 238, 148);

    rrect(268, 133, 48, 30, 7, cfg.accentOn ? '#734a0e' : '#0e1524', cfg.accentOn ? '#fbb424' : '#304262');
    ctx.font = 'bold 14px sans-serif'; ctx.fillStyle = cfg.accentOn ? '#ffe082' : '#485874';
    ctx.fillText(cfg.accentOn ? '1!' : '1', 292, 148);

    rrect(212, 167, 104, 31, 9, running ? '#872024' : '#0e6046', running ? '#ef4444' : '#10b981');
    ctx.font = 'bold 13px sans-serif'; ctx.fillStyle = '#f1f5f9';
    ctx.fillText(running ? '■  STOP' : '▶  START', 264, 183);
  }

  function drawBeatDots(phase) {
    const ts = TIME_SIGS[cfg.tsIdx];
    rrect(4, 202, 312, 34, 10, '#0e1524', '#304262');

    const n = ts.num;
    const baseR = n <= 4 ? 10 : n <= 6 ? 9 : n <= 9 ? 7 : 6;
    const extraGap = (ts.group > 0 && n > ts.group) ? (n >= 12 ? 7 : 10) : 0;
    const numGroups = ts.group > 0 ? Math.ceil(n / ts.group) : 1;
    const innerL = 22, innerR = 298;
    const availW = innerR - innerL - extraGap * Math.max(0, numGroups - 1);
    const step = n > 1 ? availW / (n - 1) : 0;
    const cy = 219;
    const pulse = (running && phase < 0.35) ? (1 - phase / 0.35) : 0;

    for (let i = 0; i < n; i++) {
      const gIdx = ts.group > 0 ? Math.floor(i / ts.group) : 0;
      const cx = n === 1 ? 160 : Math.round(innerL + i * step + gIdx * extraGap);
      const is1 = i === 0, isSec = ts.sec > 0 && (i + 1 === ts.sec);
      const active = running && i === curBeat;

      if (active) {
        const mainC = (is1 && cfg.accentOn) ? '#fbb424' : '#22d3ee';
        const hotC  = (is1 && cfg.accentOn) ? '#ffe082' : '#a5f3fc';
        const r = baseR + pulse * 2.5;
        if (pulse > 0.1) {
          ctx.beginPath(); ctx.arc(cx, cy, r + 3, 0, Math.PI * 2);
          ctx.strokeStyle = mainC; ctx.globalAlpha = pulse * 0.7; ctx.lineWidth = 1.5; ctx.stroke();
          ctx.globalAlpha = 1;
        }
        ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.fillStyle = mainC; ctx.fill();
        ctx.beginPath(); ctx.arc(cx, cy, Math.max(2, r - 3), 0, Math.PI * 2); ctx.fillStyle = hotC; ctx.fill();
        if (n <= 9) {
          ctx.font = 'bold 9px sans-serif'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
          ctx.fillStyle = '#0a0f1c'; ctx.fillText(String(i + 1), cx, cy + 0.5);
        }
      } else {
        const rim = (is1 && cfg.accentOn) ? '#734a0e' : (isSec ? '#386e82' : '#304262');
        ctx.beginPath(); ctx.arc(cx, cy, baseR, 0, Math.PI * 2);
        ctx.fillStyle = '#141d30'; ctx.fill();
        ctx.strokeStyle = rim; ctx.lineWidth = is1 && cfg.accentOn ? 1.8 : 1.1; ctx.stroke();
        if (n <= 9) {
          ctx.font = '9px sans-serif'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
          ctx.fillStyle = is1 ? '#8495b0' : '#485874'; ctx.fillText(String(i + 1), cx, cy + 0.5);
        }
      }
    }
  }

  // ── Render: Time Signature & Settings Overlays ──
  function drawTimeSigOverlay() {
    ctx.font = 'bold 18px sans-serif'; ctx.textAlign = 'left'; ctx.textBaseline = 'middle';
    ctx.fillStyle = '#f1f5f9'; ctx.fillText('Taktart', 12, 20);
    rrect(228, 6, 84, 28, 8, '#1e2c46', '#304262');
    ctx.font = 'bold 11px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = '#f1f5f9';
    ctx.fillText('ZURÜCK', 270, 20);

    for (let row = 0; row < 2; row++) {
      const ry = row === 0 ? 48 : 136;
      for (let col = 0; col < 5; col++) {
        const idx = row * 5 + col;
        const ts = TIME_SIGS[idx];
        const sel = idx === cfg.tsIdx;
        const tx = 8 + col * 62;
        rrect(tx, ry, 56, 76, 9, sel ? '#1a3e54' : '#141d30', sel ? '#22d3ee' : '#304262');
        ctx.font = ts.label.length >= 4 ? 'bold 15px sans-serif' : 'bold 18px sans-serif';
        ctx.textAlign = 'center'; ctx.fillStyle = sel ? '#a5f3fc' : '#f1f5f9';
        ctx.fillText(ts.label, tx + 28, ry + 28);
        ctx.font = '9px sans-serif'; ctx.fillStyle = sel ? '#f1f5f9' : '#8495b0';
        ctx.fillText(ts.desc, tx + 28, ry + 56);
      }
    }
  }

  function drawSettingsOverlay() {
    ctx.font = 'bold 17px sans-serif'; ctx.textAlign = 'left'; ctx.textBaseline = 'middle';
    ctx.fillStyle = '#f1f5f9'; ctx.fillText('Einstellungen', 12, 18);
    rrect(228, 4, 84, 26, 8, '#0e6046', '#10b981');
    ctx.font = 'bold 11px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = '#f1f5f9';
    ctx.fillText('FERTIG', 270, 17);

    const rows = [
      ['Klang',               KIT_NAMES[cfg.soundKit],      '#ffe082'],
      ['Lautstärke',          VOL_NAMES[cfg.volume],        '#a5f3fc'],
      ['Notennamen',          NOTE_SYS_NAMES[cfg.noteSys],  '#10b981'],
      ['Dirigenten-Spur',     cfg.showGuide ? 'AN' : 'AUS', cfg.showGuide ? '#a5f3fc' : '#8495b0'],
      ['Display wach halten', cfg.keepAwake ? 'AN' : 'AUS', cfg.keepAwake ? '#10b981' : '#8495b0'],
    ];
    rows.forEach(([lbl, val, col], idx) => {
      const y = 40 + idx * 35;
      rrect(8, y, 304, 30, 7, '#141d30', '#304262');
      ctx.font = '12px sans-serif'; ctx.textAlign = 'left'; ctx.fillStyle = '#f1f5f9';
      ctx.fillText(lbl, 20, y + 15);
      rrect(190, y + 3, 114, 24, 6, '#1e2c46', col);
      ctx.font = 'bold 11px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = col;
      ctx.fillText(val, 247, y + 15);
    });

    ctx.font = '9px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = '#64748b';
    ctx.fillText('iPhone-Tipp: Seitlichen Stummschalter für Ton auf laut stellen', 160, 224);
  }

  // ── Render: Tuner (Flugzeug-Einweiser & Klassische Nadel) ──
  function drawMarshallerTuner(now) {
    const hasNote = !tunerRefTone && tunerState.active;
    const inTune = hasNote && tunerState.inTune;
    const isFlat = hasNote && !inTune && tunerState.cents < -4;
    const isSharp = hasNote && !inTune && tunerState.cents > 4;
    const stateCol = tunerRefTone ? '#ffe082' : !hasNote ? '#485874' : inTune ? '#10b981' : (isFlat ? '#a5f3fc' : '#ef4444');

    ctx.save();
    ctx.translate(4, 30);
    ctx.beginPath(); ctx.roundRect(0, 0, 204, 168, 10); ctx.clip();
    rrect(0, 0, 204, 168, 10, '#141d30', inTune ? '#10b981' : (tunerRefTone ? '#fbb424' : '#304262'));

    ctx.fillStyle = '#181e2c'; ctx.fillRect(0, 144, 204, 24);
    ctx.fillStyle = '#304262'; ctx.fillRect(0, 144, 204, 1);
    ctx.fillStyle = '#404c62';
    for (let rx = 18; rx < 186; rx += 28) ctx.fillRect(rx, 154, 14, 3);

    let glow = 'rgba(42, 62, 100, 0.22)';
    if (inTune) glow = 'rgba(16, 185, 129, 0.24)';
    else if (isFlat) glow = 'rgba(34, 211, 238, 0.18)';
    else if (isSharp) glow = 'rgba(239, 68, 68, 0.18)';
    else if (tunerRefTone) glow = 'rgba(251, 180, 36, 0.18)';
    ctx.beginPath(); ctx.arc(102, 86, 60, 0, Math.PI * 2); ctx.fillStyle = glow; ctx.fill();

    ctx.font = '9px sans-serif'; ctx.textAlign = 'left'; ctx.textBaseline = 'top'; ctx.fillStyle = '#526585';
    ctx.fillText('EINWEISER', 9, 7);

    const idleSway = Math.sin((now % 2400) / 2400 * Math.PI * 2);
    const sev = hasNote ? Math.max(0.25, Math.min(1, (Math.abs(tunerState.cents) - 4) / 38)) : 0;
    const period = lerp(740, 430, sev);
    const gestPh = (now % period) / period;
    const gestWave = 0.5 - 0.5 * Math.cos(gestPh * Math.PI * 2);

    if (isFlat) {
      const shift = gestPh * 26;
      for (let k = 0; k < 2; k++) {
        const cy = 112 - ((shift + k * 14) % 28);
        const a = Math.max(0.15, Math.min(0.92, 1 - Math.abs(cy - 98) / 18));
        drawChevronUp(22, cy, 8, `rgba(165, 243, 252, ${a.toFixed(2)})`);
        drawChevronUp(182, cy, 8, `rgba(165, 243, 252, ${a.toFixed(2)})`);
      }
    } else if (isSharp) {
      const shift = gestPh * 26;
      for (let k = 0; k < 2; k++) {
        const cy = 84 + ((shift + k * 14) % 28);
        const a = Math.max(0.15, Math.min(0.92, 1 - Math.abs(cy - 98) / 18));
        drawChevronDown(22, cy, 8, `rgba(239, 68, 68, ${a.toFixed(2)})`);
        drawChevronDown(182, cy, 8, `rgba(239, 68, 68, ${a.toFixed(2)})`);
      }
    }

    const cx = 102;
    const bobY = inTune ? Math.sin((now % 520) / 520 * Math.PI * 2) * -2.8
               : (isFlat ? -gestWave * 2.5 : (isSharp ? gestWave * 2.5 : idleSway * 1.2));
    const torsoY = 92 + bobY * 0.6, headY = 66 + bobY;

    wideLine(cx - 8, torsoY + 34, cx - 10, 149, 7, '#1e2638');
    wideLine(cx + 8, torsoY + 34, cx + 10, 149, 7, '#1e2638');
    rrect(cx - 17, 146, 12, 6, 2, '#121620', null);
    rrect(cx + 5, 146, 12, 6, 2, '#121620', null);

    rrect(cx - 16, torsoY, 32, 39, 8, '#c4e22e', null);
    ctx.beginPath(); ctx.moveTo(cx - 6, torsoY); ctx.lineTo(cx + 6, torsoY); ctx.lineTo(cx, torsoY + 12);
    ctx.fillStyle = '#2a364e'; ctx.fill();
    ctx.fillStyle = '#92ae22'; ctx.fillRect(cx, torsoY + 12, 1, 26);
    ctx.fillStyle = '#e4ecf5';
    ctx.fillRect(cx - 15, torsoY + 24, 30, 4);
    ctx.fillRect(cx - 11, torsoY + 3, 4, 22);
    ctx.fillRect(cx + 7, torsoY + 3, 4, 22);

    ctx.fillStyle = '#f8ceaa'; ctx.fillRect(cx - 4, headY + 10, 8, 8);
    ctx.beginPath(); ctx.arc(cx, headY, 12, 0, Math.PI * 2); ctx.fill();
    rrect(cx - 11, headY - 12, 22, 6, 3, '#243048', null);
    ctx.fillStyle = '#384868'; ctx.fillRect(cx - 12, headY - 8, 24, 2);
    ctx.beginPath(); ctx.arc(cx, headY - 2, 13.5, Math.PI * 1.05, Math.PI * 1.95);
    ctx.strokeStyle = '#202634'; ctx.lineWidth = 2.4; ctx.stroke();
    rrect(cx - 16, headY - 5, 5, 11, 2, inTune ? '#10b981' : '#fbb424', null);
    rrect(cx + 12, headY - 5, 5, 11, 2, inTune ? '#10b981' : '#fbb424', null);

    const ly = isFlat ? -2 : (isSharp ? 2 : 0);
    ctx.fillStyle = '#0a0f1c';
    ctx.beginPath(); ctx.arc(cx - 4, headY - 1 + ly, 2, 0, Math.PI * 2); ctx.fill();
    ctx.beginPath(); ctx.arc(cx + 4, headY - 1 + ly, 2, 0, Math.PI * 2); ctx.fill();
    ctx.fillStyle = '#fff'; ctx.fillRect(cx - 5, headY - 2 + ly, 1, 1); ctx.fillRect(cx + 3, headY - 2 + ly, 1, 1);
    if (inTune) {
      ctx.beginPath(); ctx.arc(cx, headY + 3.5, 3.5, 0.1, Math.PI - 0.1); ctx.fillStyle = '#b43e3e'; ctx.fill();
    } else if (isFlat || isSharp) {
      ctx.fillStyle = '#914e44'; ctx.fillRect(cx - 3, headY + 6, 7, 1.3);
    } else {
      ctx.beginPath(); ctx.arc(cx, headY + 3, 4, 0.2, Math.PI - 0.2); ctx.strokeStyle = '#914e44'; ctx.lineWidth = 1.3; ctx.stroke();
    }

    const lShX = cx - 15, rShX = cx + 15, shY = torsoY + 6;
    let wrDx, wrY, tipDx, tipDy, wandCol, wandCore;
    if (inTune) {
      wrDx = 11; wrY = 66 + bobY; tipDx = -24; tipDy = -26;
      wandCol = '#10b981'; wandCore = '#b4ffd2';
    } else if (isFlat) {
      wrDx = lerp(36, 24, gestWave); wrY = lerp(104, 68 - 6 * sev, gestWave);
      tipDx = lerp(14, -8, gestWave); tipDy = lerp(-18, -26, gestWave);
      wandCol = '#22d3ee'; wandCore = '#a5f3fc';
    } else if (isSharp) {
      wrDx = lerp(35, 40, gestWave); wrY = lerp(90, 120 + 5 * sev, gestWave);
      tipDx = lerp(20, 16, gestWave); tipDy = lerp(4, 22, gestWave);
      wandCol = '#ef4444'; wandCore = '#ffbeaa';
    } else if (tunerRefTone) {
      wrDx = 32; wrY = 112 + idleSway * 2; tipDx = 14; tipDy = -18;
      wandCol = '#fbb424'; wandCore = '#ffe082';
    } else {
      wrDx = 30; wrY = 118 + idleSway * 2; tipDx = 14; tipDy = 16;
      wandCol = '#734a0e'; wandCore = '#fbb424';
    }

    const lWrX = cx - wrDx, rWrX = cx + wrDx;
    const lTipX = lWrX - tipDx, lTipY = wrY + tipDy;
    const rTipX = rWrX + tipDx, rTipY = wrY + tipDy;
    const [lElX, lElY] = solveArm3D(lShX, shY, lWrX, wrY, 12, 24, 24, -0.82, 0.56, -0.10);
    const [rElX, rElY] = solveArm3D(rShX, shY, rWrX, wrY, 12, 24, 24,  0.82, 0.56, -0.10);

    wideLine(lShX, shY, lElX, lElY, 5.4, '#303e5c'); wideLine(lElX, lElY, lWrX, wrY, 4.6, '#303e5c');
    wideLine(rShX, shY, rElX, rElY, 5.4, '#303e5c'); wideLine(rElX, rElY, rWrX, wrY, 4.6, '#303e5c');

    const drawWand = (wx, wy, tx, ty) => {
      const hx = lerp(wx, tx, 0.22), hy = lerp(wy, ty, 0.22);
      if (hasNote || tunerRefTone) { ctx.globalAlpha = 0.35; wideLine(hx, hy, tx, ty, 8, wandCol); ctx.globalAlpha = 1; }
      wideLine(hx, hy, tx, ty, 4.6, wandCol);
      wideLine(hx, hy, tx, ty, 2.0, wandCore);
      wideLine(wx, wy, hx, hy, 4.0, '#1a1e2a');
      ctx.beginPath(); ctx.arc(wx, wy, 3, 0, Math.PI * 2); ctx.fillStyle = '#f8ceaa'; ctx.fill();
    };
    drawWand(lWrX, wrY, lTipX, lTipY);
    drawWand(rWrX, wrY, rTipX, rTipY);

    if (inTune) {
      const sp = Math.sin((now % 600) / 600 * Math.PI * 2) > 0 ? 4 : 2;
      const sy = 44 + bobY;
      const star = (x, y, sz, c) => { ctx.fillStyle = c; ctx.fillRect(x - sz, y, sz * 2 + 1, 1.5); ctx.fillRect(x, y - sz, 1.5, sz * 2 + 1); };
      star(cx, sy - 16, sp + 1, '#ffe082');
      star(cx - 26, sy - 6, sp, '#b4ffd2');
      star(cx + 26, sy - 6, sp, '#b4ffd2');
    }
    ctx.restore();
    rrect(4, 30, 204, 168, 10, null, inTune ? '#10b981' : (tunerRefTone ? '#fbb424' : '#304262'));

    // Right Info Column (tap Note Card to toggle C D E H <-> Do Re Mi)
    rrect(212, 30, 104, 56, 9, '#141d30', inTune ? '#10b981' : '#304262');
    ctx.font = 'bold 8.5px sans-serif'; ctx.textAlign = 'right'; ctx.textBaseline = 'top';
    ctx.fillStyle = '#64748b'; ctx.fillText(cfg.noteSys === 1 ? 'Do⇄H' : 'H⇄Do', 311, 34);
    ctx.textBaseline = 'middle';
    if (tunerRefTone) {
      ctx.font = 'bold 26px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = '#ffe082';
      ctx.fillText(cfg.noteSys === 1 ? 'La4' : 'A4', 264, 60);
    } else if (hasNote) {
      const nm = noteName(tunerState.noteIdx);
      const oct = String(tunerState.octave);
      const fs = nm.length >= 4 ? 20 : (nm.length === 3 ? 23 : 28);
      ctx.font = `bold ${fs}px sans-serif`;
      const nmW = ctx.measureText(nm).width;
      const sx = 264 - (nmW + 10) / 2;
      ctx.textAlign = 'left'; ctx.fillStyle = stateCol; ctx.fillText(nm, sx, 60);
      ctx.font = 'bold 13px sans-serif'; ctx.fillStyle = '#f1f5f9';
      ctx.fillText(oct, sx + nmW + 2, 64);
    } else {
      ctx.font = 'bold 26px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = '#485874'; ctx.fillText('--', 264, 60);
    }

    const stBg = tunerRefTone ? '#734a0e' : !hasNote ? '#0e1524' : inTune ? '#0e6046' : (isFlat ? '#12586c' : '#872024');
    const stBd = tunerRefTone ? '#fbb424' : !hasNote ? '#304262' : inTune ? '#10b981' : (isFlat ? '#22d3ee' : '#ef4444');
    rrect(212, 90, 104, 34, 8, stBg, stBd);
    ctx.font = 'bold 12px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = (hasNote || tunerRefTone) ? '#f1f5f9' : '#8495b0';
    ctx.fillText(tunerRefTone ? (cfg.noteSys === 1 ? 'TON La4' : 'TON A4') : !hasNote ? (micActive ? 'HÖRE ZU' : 'MIKRO AUS') : inTune ? 'RICHTIG!' : (isFlat ? 'ZU TIEF ▲' : 'ZU HOCH ▼'), 264, 107);

    rrect(212, 128, 104, 32, 8, '#141d30', '#304262');
    ctx.font = 'bold 12px sans-serif'; ctx.fillStyle = (hasNote || tunerRefTone) ? '#f1f5f9' : '#485874';
    ctx.fillText(tunerRefTone ? `${cfg.a4Hz}.0 Hz` : hasNote ? `${tunerState.freqHz.toFixed(1)} Hz` : '--- Hz', 264, 144);

    rrect(212, 164, 104, 34, 8, '#141d30', '#304262');
    rrect(222, 175, 84, 6, 3, '#0a0f1c', null);
    ctx.fillStyle = '#146e50'; ctx.fillRect(260, 174, 9, 8);
    if (hasNote) {
      const dotX = 264 + Math.max(-1, Math.min(1, tunerState.cents / 50)) * 38;
      ctx.beginPath(); ctx.arc(dotX, 178, 5, 0, Math.PI * 2); ctx.fillStyle = stateCol; ctx.fill();
      ctx.beginPath(); ctx.arc(dotX, 178, 2, 0, Math.PI * 2); ctx.fillStyle = '#fff'; ctx.fill();
    }
    ctx.font = '9px sans-serif'; ctx.fillStyle = hasNote ? stateCol : '#485874';
    ctx.fillText(hasNote ? `${tunerState.cents >= 0 ? '+' : ''}${Math.round(tunerState.cents)} ct` : '♭     0     ♯', 264, 190);
  }

  function drawTunerScreen(now) {
    rrect(4, 2, 78, 25, 8, '#1e2c46', '#304262');
    ctx.beginPath(); ctx.moveTo(11, 14); ctx.lineTo(18, 9); ctx.lineTo(18, 19); ctx.fillStyle = '#f1f5f9'; ctx.fill();
    ctx.font = 'bold 11px sans-serif'; ctx.textAlign = 'left'; ctx.textBaseline = 'middle'; ctx.fillText('METRO', 22, 15);

    const isMarsh = cfg.tunerView === 1;
    rrect(87, 2, 140, 25, 12, isMarsh ? '#2a3420' : '#182c44', isMarsh ? '#10b981' : '#22d3ee');
    ctx.font = 'bold 11px sans-serif'; ctx.textAlign = 'left'; ctx.fillStyle = '#f1f5f9';
    ctx.fillText(isMarsh ? 'EINWEISER' : 'NADEL', 99, 15);
    ctx.font = '9px sans-serif'; ctx.textAlign = 'right'; ctx.fillStyle = isMarsh ? '#10b981' : '#22d3ee';
    ctx.fillText('⇄', 220, 15);

    rrect(232, 2, 84, 25, 8, tunerRefTone ? '#734a0e' : '#1e2c46', tunerRefTone ? '#fbb424' : '#304262');
    ctx.font = 'bold 10px sans-serif'; ctx.textAlign = 'center';
    ctx.fillStyle = tunerRefTone ? '#ffe082' : '#f1f5f9';
    const refLbl = cfg.noteSys === 1 ? 'TON La4' : 'TON A4';
    ctx.fillText(tunerRefTone ? `🔊 ${refLbl}` : `🔇 ${refLbl}`, 274, 15);

    if (isMarsh) {
      drawMarshallerTuner(now);
    } else {
      const hasNote = !tunerRefTone && tunerState.active;
      const stateCol = tunerRefTone ? '#fbb424' : !hasNote ? '#485874' : tunerState.inTune ? '#10b981' : (tunerState.cents < 0 ? '#22d3ee' : '#ef4444');
      rrect(4, 32, 312, 165, 10, '#141d30', (hasNote && tunerState.inTune) ? '#10b981' : '#304262');

      const CX = 160, CY = 186, R_OUT = 132, R_IN = 118, MAX_ANG = 1.06;
      for (let c = -50; c <= 50; c += 5) {
        const ang = (c / 50) * MAX_ANG, sn = Math.sin(ang), cs = Math.cos(ang);
        const major = c % 25 === 0, center = c === 0;
        const r0 = center ? R_IN - 6 : (major ? R_IN - 3 : R_IN + 2);
        const col = center ? '#10b981' : (Math.abs(c) <= 5 ? '#1c7858' : (major ? '#8495b0' : '#304262'));
        wideLine(CX + sn * r0, CY - cs * r0, CX + sn * R_OUT, CY - cs * R_OUT, center ? 2.4 : (major ? 1.6 : 1.0), col);
      }
      ctx.beginPath(); ctx.moveTo(CX - 5, CY - R_OUT - 9); ctx.lineTo(CX + 5, CY - R_OUT - 9); ctx.lineTo(CX, CY - R_OUT - 3);
      ctx.fillStyle = (hasNote && tunerState.inTune) ? '#10b981' : '#248260'; ctx.fill();

      ctx.font = '10px sans-serif'; ctx.textAlign = 'center';
      ctx.fillStyle = (hasNote && tunerState.cents < -4) ? '#a5f3fc' : '#485874'; ctx.fillText('♭ zu tief', 44, 96);
      ctx.fillStyle = (hasNote && tunerState.cents > 4) ? '#ef4444' : '#485874'; ctx.fillText('zu hoch ♯', 276, 96);

      if (hasNote) {
        const ang = Math.max(-1, Math.min(1, tunerState.cents / 50)) * MAX_ANG;
        const sn = Math.sin(ang), cs = Math.cos(ang);
        wideLine(CX + sn * 34, CY - cs * 34, CX + sn * (R_OUT - 3), CY - cs * (R_OUT - 3), 2.8, stateCol);
        ctx.beginPath(); ctx.arc(CX + sn * (R_OUT - 3), CY - cs * (R_OUT - 3), 3, 0, Math.PI * 2); ctx.fillStyle = '#fff'; ctx.fill();
      }

      // Note-System quick toggle badge (top-right inside gauge: x=254..310, y=37..55)
      rrect(254, 37, 56, 18, 6, '#1e2c46', '#304262');
      ctx.font = 'bold 9px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = '#a5f3fc';
      ctx.fillText(cfg.noteSys === 1 ? 'Do ⇄ H' : 'H ⇄ Do', 282, 46);

      if (tunerRefTone) {
        ctx.font = 'bold 28px sans-serif'; ctx.fillStyle = '#ffe082';
        ctx.fillText(cfg.noteSys === 1 ? 'La4' : 'A4', CX, 122);
        ctx.font = 'bold 13px sans-serif'; ctx.fillStyle = '#f1f5f9'; ctx.fillText(`Referenzton  ${cfg.a4Hz} Hz`, CX, 156);
        ctx.font = '9px sans-serif'; ctx.fillStyle = '#8495b0'; ctx.fillText('Mikrofon pausiert (TON zum Stoppen)', CX, 180);
      } else if (hasNote) {
        const nm = noteName(tunerState.noteIdx);
        ctx.font = 'bold 30px sans-serif';
        const nmW = ctx.measureText(nm).width;
        const sx = CX - (nmW + 12) / 2;
        ctx.textAlign = 'left'; ctx.fillStyle = stateCol; ctx.fillText(nm, sx, 122);
        ctx.font = 'bold 14px sans-serif'; ctx.fillStyle = '#f1f5f9';
        ctx.fillText(String(tunerState.octave), sx + nmW + 3, 126);
        ctx.font = 'bold 13px sans-serif'; ctx.textAlign = 'center';
        ctx.fillStyle = tunerState.inTune ? '#10b981' : '#f1f5f9';
        const ctTxt = tunerState.inTune ? 'RICHTIG!' : `${tunerState.cents >= 0 ? '+' : ''}${Math.round(tunerState.cents)} ct`;
        ctx.fillText(`${tunerState.freqHz.toFixed(1)} Hz  |  ${ctTxt}`, CX, 162);
      } else {
        ctx.font = 'bold 26px sans-serif'; ctx.fillStyle = '#485874'; ctx.fillText('--', CX, 122);
        ctx.font = '13px sans-serif'; ctx.fillStyle = '#8495b0'; ctx.fillText(micActive ? 'Warte auf Ton...' : 'Mikrofon nicht aktiv', CX, 156);
        ctx.font = '9px sans-serif'; ctx.fillStyle = '#485874'; ctx.fillText('Tippen für Flugzeug-Einweiser', CX, 180);
      }
    }

    // Bottom Bar (Live Mic VU + A4 Calibration)
    rrect(4, 202, 312, 34, 9, '#0e1524', '#304262');
    ctx.font = '9px sans-serif'; ctx.textAlign = 'left'; ctx.fillStyle = '#8495b0'; ctx.fillText('MIC', 12, 219);
    rrect(36, 213, 122, 12, 3, '#0a0f1c', '#304262');
    if (!tunerRefTone) {
      const lit = Math.round(tunerState.level * 16);
      for (let i = 0; i < 16; i++) {
        ctx.fillStyle = i < lit ? (i >= 13 ? '#ef4444' : i >= 9 ? '#fbb424' : '#10b981') : '#161e2e';
        ctx.fillRect(39 + i * 7, 215, 5, 8);
      }
    } else {
      ctx.font = '8px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = '#fbb424'; ctx.fillText('AUSGABE AKTIV', 97, 219);
    }

    rrect(168, 206, 30, 26, 6, '#1e2c46', '#304262'); ctx.fillStyle = '#f1f5f9'; ctx.fillRect(178, 218, 10, 2);
    ctx.font = 'bold 12px sans-serif'; ctx.textAlign = 'center'; ctx.fillStyle = '#f1f5f9'; ctx.fillText(`${cfg.a4Hz}Hz`, 239, 219);
    rrect(280, 206, 30, 26, 6, '#1e2c46', '#304262'); ctx.fillStyle = '#f1f5f9'; ctx.fillRect(290, 218, 10, 2); ctx.fillRect(294, 214, 2, 10);
  }

  // ── Pointer / Touch Handling ──
  function inRect(x, y, rx, ry, rw, rh) { return x >= rx && x < rx + rw && y >= ry && y < ry + rh; }

  function canvasCoords(ev) {
    const r = canvas.getBoundingClientRect();
    return [((ev.clientX - r.left) / r.width) * LOGICAL_W, ((ev.clientY - r.top) / r.height) * LOGICAL_H];
  }

  canvas.addEventListener('pointerdown', (ev) => {
    ev.preventDefault();
    ensureAudio();
    const [x, y] = canvasCoords(ev);
    const now = performance.now();

    if (uiScreen === 0) {
      if (inRect(x, y, 0, 0, 155, 29) || inRect(x, y, 4, 30, 204, 168)) {
        cfg.viewMode ^= 1; trail.length = 0; saveCfg(); playUiClick();
      } else if (inRect(x, y, 156, 0, 122, 29)) {
        enterTuner();
      } else if (inRect(x, y, 279, 0, 41, 29)) {
        uiScreen = 2; playUiClick();
      } else if (inRect(x, y, 212, 30, 104, 34) || inRect(x, y, 266, 98, 52, 32)) {
        handleTap(now);
      } else if (inRect(x, y, 212, 66, 52, 31)) {
        setBpm(cfg.bpm - 1); bpmHoldDir = -1; bpmHoldStart = bpmHoldLast = now;
      } else if (inRect(x, y, 264, 66, 54, 31)) {
        setBpm(cfg.bpm + 1); bpmHoldDir = +1; bpmHoldStart = bpmHoldLast = now;
      } else if (inRect(x, y, 212, 98, 54, 32) || inRect(x, y, 0, 202, 320, 38)) {
        uiScreen = 1; playUiClick();
      } else if (inRect(x, y, 212, 132, 54, 32)) {
        cfg.soundOn = !cfg.soundOn; saveCfg(); playUiClick();
      } else if (inRect(x, y, 266, 132, 52, 32)) {
        cfg.accentOn = !cfg.accentOn; saveCfg();
        if (cfg.soundOn && !running) scheduleBeatAudio(actx.currentTime, cfg.accentOn);
      } else if (inRect(x, y, 212, 166, 106, 34)) {
        toggleMetro();
      }
    } else if (uiScreen === 1) {
      if (inRect(x, y, 220, 0, 100, 42)) { uiScreen = 0; return; }
      for (let row = 0; row < 2; row++) {
        const ry = row === 0 ? 48 : 136;
        for (let col = 0; col < 5; col++) {
          const tx = 8 + col * 62;
          if (inRect(x, y, tx - 3, ry - 4, 62, 82)) {
            cfg.tsIdx = row * 5 + col; curBeat = 0; nextSchedBeat = 0; trail.length = 0;
            saveCfg(); playUiClick(); uiScreen = 0; return;
          }
        }
      }
    } else if (uiScreen === 2) {
      if (inRect(x, y, 220, 0, 100, 36)) { uiScreen = 0; return; }
      if (inRect(x, y, 6, 38, 308, 34)) {
        cfg.soundKit = (cfg.soundKit + 1) % 3; saveCfg();
        if (cfg.soundOn) scheduleBeatAudio(actx.currentTime, true);
      } else if (inRect(x, y, 6, 73, 308, 34)) {
        cfg.volume = (cfg.volume + 1) % 3; saveCfg();
        if (cfg.soundOn) scheduleBeatAudio(actx.currentTime, true);
      } else if (inRect(x, y, 6, 108, 308, 34)) {
        cfg.noteSys ^= 1; saveCfg(); playUiClick();
      } else if (inRect(x, y, 6, 143, 308, 34)) {
        cfg.showGuide = !cfg.showGuide; saveCfg();
      } else if (inRect(x, y, 6, 178, 308, 34)) {
        cfg.keepAwake = !cfg.keepAwake; saveCfg(); updateWakeLock();
      }
    } else if (uiScreen === 3) {
      if (inRect(x, y, 0, 0, 84, 32)) {
        leaveTuner(); playUiClick();
      } else if ((cfg.tunerView === 1 && inRect(x, y, 212, 30, 104, 58)) ||
                 (cfg.tunerView === 0 && inRect(x, y, 250, 32, 66, 30))) {
        cfg.noteSys ^= 1; saveCfg(); playUiClick();
      } else if (inRect(x, y, 85, 0, 144, 32) || inRect(x, y, 4, 32, 312, 166)) {
        cfg.tunerView ^= 1; saveCfg(); playUiClick();
      } else if (inRect(x, y, 229, 0, 91, 32)) {
        setRefTone(!tunerRefTone);
      } else if (inRect(x, y, 162, 202, 44, 38) && cfg.a4Hz > 430) {
        cfg.a4Hz--; saveCfg(); if (refOsc) refOsc.frequency.setValueAtTime(cfg.a4Hz, actx.currentTime);
      } else if (inRect(x, y, 272, 202, 48, 38) && cfg.a4Hz < 450) {
        cfg.a4Hz++; saveCfg(); if (refOsc) refOsc.frequency.setValueAtTime(cfg.a4Hz, actx.currentTime);
      }
    }
  });
  window.addEventListener('pointerup', () => { bpmHoldDir = 0; });
  window.addEventListener('pointercancel', () => { bpmHoldDir = 0; });

  // Keyboard shortcuts for desktop testing too
  window.addEventListener('keydown', (e) => {
    if (e.code === 'Space') { e.preventDefault(); if (uiScreen === 0) toggleMetro(); else if (uiScreen === 3) setRefTone(!tunerRefTone); }
    else if (e.code === 'ArrowUp' && uiScreen === 0) { e.preventDefault(); setBpm(cfg.bpm + (e.shiftKey ? 5 : 1)); }
    else if (e.code === 'ArrowDown' && uiScreen === 0) { e.preventDefault(); setBpm(cfg.bpm - (e.shiftKey ? 5 : 1)); }
    else if (e.key === 'm' || e.key === 'M') { if (uiScreen === 0) { cfg.viewMode ^= 1; trail.length = 0; saveCfg(); } else if (uiScreen === 3) { cfg.tunerView ^= 1; saveCfg(); } }
    else if ((e.key === 't' || e.key === 'T') && uiScreen === 0) { handleTap(performance.now()); }
  });

  // ── Main Animation Loop ──
  function frame(now) {
    try {
      resizeCanvas();

      // Advance visual beat from sample-accurate Web Audio queue
      if (running && actx) {
        const t = actx.currentTime;
        while (beatQueue.length && beatQueue[0].time <= t) {
          const ev = beatQueue.shift();
          curBeat = ev.beat;
          visBeatTime = ev.time;
          visNextTime = ev.next;
        }
      }

      if (bpmHoldDir !== 0 && uiScreen === 0) {
        const held = now - bpmHoldStart;
        if (held > 360) {
          const stepInt = held > 1150 ? 90 : 75;
          const delta = held > 1150 ? bpmHoldDir * 5 : bpmHoldDir;
          if (now - bpmHoldLast >= stepInt) { bpmHoldLast = now; setBpm(cfg.bpm + delta); }
        }
      }

      if (uiScreen === 3) updateTuner(now);

      const iv = Math.max(0.1, visNextTime - visBeatTime);
      const phase = (running && actx)
        ? Math.max(0, Math.min(0.999, (actx.currentTime - visBeatTime) / iv))
        : 0;

      ctx.setTransform(scaleX, 0, 0, scaleY, 0, 0);
      ctx.fillStyle = '#0a0f1c';
      ctx.fillRect(0, 0, LOGICAL_W, LOGICAL_H);

      if (uiScreen === 0) {
        drawTopBar();
        drawStage(now, phase);
        drawControls(now);
        drawBeatDots(phase);
      } else if (uiScreen === 1) {
        drawTimeSigOverlay();
      } else if (uiScreen === 2) {
        drawSettingsOverlay();
      } else {
        drawTunerScreen(now);
      }
    } catch (_) {}

    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
})();
