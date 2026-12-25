(() => {
  'use strict';

  /* Exact mirror of RobinKey enum in core/live_app.h */
  const K = Object.fromEntries(
    ['NONE','ESC','LEFT','RIGHT','ENTER','G','U','SPACE','P','H','J','K','O',
     '1','2','3','4','5','6','7','BACKSPACE','X','I','L','B','A','F','M','T',
     'F1','F2','F3','F4','HOME','R','0'].map((k, i) => [k, i])
  );
  const TIERS = ['Auto', 'Ultra', 'High', 'Medium', 'Low', 'Eco'];
  const TIER_DPR = [1.0, 2.0, 2.0, 1.5, 1.0, 1.0];
  const TIER_MAX_PX = [850000, 0, 0, 2200000, 850000, 520000];
  const SW_RE = /swiftshader|llvmpipe|software|basic render|softpipe|lavapipe/i;
  const CN_WV_RE = /MicroMessenger|QQ\/|TIM\/|BiliApp|BytedanceWebview|aweme|NewsArticle|Quark|UCBrowser|baiduboxapp|MiuiBrowser|HeyTapBrowser|VivoBrowser|HuaweiBrowser|ArkWeb|Weibo|AliApp|DingTalk/i;
  const MOB_UA_RE = /Android|iPhone|iPad|iPod|HarmonyOS|OpenHarmony|Mobile/i;
  const TOGGLE_KEYS = new Set(['H', 'J', 'K', 'O', 'L', 'A', 'M', 'T', 'SPACE']);
  const IS_ZH = /^zh/i.test(navigator.language || '');

  /* Mirror of ROBIN_HOST_* bitflags in renderer/gpu_profile.h */
  const HOST_MOBILE = 1, HOST_LOW_SPEC = 2, HOST_SEVERE_MEM = 4, HOST_CN_WEBVIEW = 8, HOST_SOFTWARE = 16;

  const CAM_PRESETS = [['Full',0,'F1'], ['Waist',1,'F2'], ['Face',2,'F3'], ['Behind',3,'F4']];
  const CAM_ACTIONS = [['Reset','R','R'], ['Follow Head','T','T','btn-follow']];
  const MOODS = ['Calm', 'Warm', 'Cheerful', 'Serious', 'Urgent', 'Concerned', 'Surprised'];
  const GESTURE_ACTIONS = [['Release','U','U'], ['Idle','I','I'], ['Stop','X','X']];
  const SWITCHES = [
    ['Look Cam','L','L','btn-look',1], ['Auto Blink','A','A','btn-auto-blink',1],
    ['Blink Now','B','B'], ['Face Pose','F','F','btn-face'],
    ['Mouth Test','M','M','btn-mouth'], ['Pause','SPACE','Spc','btn-pause'],
    ['Skirt Hand','H','H','btn-sk-hand'], ['Skirt Arm','J','J','btn-sk-fore'],
    ['Eye Squash','K','K','btn-eye-sq'], ['Eye Glance','O','O','btn-eye-gl'],
  ];

  const $ = (id) => document.getElementById(id);
  const canvas = $('canvas'), gestureSelect = $('gesture-select');
  const tierSelect = $('tier-select'), drawer = $('drawer'), drawerToggle = $('drawer-toggle');

  let Module = null, api = null, ready = false, texStat = '';
  let swWarnDismissed = false, perfWarnDismissed = false, perfBannerTimer = 0;
  let userTier = 0, isPaused = false, lastFpsTxt = '', lastStatusTxt = '';
  let lowFpsStreak = 0, highFpsStreak = 0, drsScale = 1.0, watchdogCooldownUntil = 0;

  function sGet(k) { try { return sessionStorage.getItem(k); } catch { return null; } }
  function sSet(k, v) { try { sessionStorage.setItem(k, v); } catch {} }
  function sDel(k) { try { sessionStorage.removeItem(k); } catch {} }

  function detectHostProfile() {
    const ua = navigator.userAgent || '';
    const coarse = !!window.matchMedia?.('(pointer: coarse)').matches;
    const minSide = Math.min(window.screen?.width || 9999, window.screen?.height || 9999);
    const isMobile = MOB_UA_RE.test(ua) || (navigator.maxTouchPoints > 1 && (coarse || minSide <= 840));
    const isCnWebView = CN_WV_RE.test(ua);
    const mem = Number(navigator.deviceMemory) || 0;
    const cores = Number(navigator.hardwareConcurrency) || 0;
    const conn = navigator.connection || navigator.mozConnection || navigator.webkitConnection;
    const saveData = !!conn?.saveData || /^(slow-2g|2g)$/i.test(conn?.effectiveType || '');
    const reducedMotion = !!window.matchMedia?.('(prefers-reduced-motion: reduce)').matches;
    const lostTs = Number(sGet('robin_ctx_lost') || 0);
    const postCrash = lostTs > 0 && (Date.now() - lostTs) < 120000;

    let flags = 0;
    if (isMobile) flags |= HOST_MOBILE;
    if (isCnWebView) flags |= HOST_CN_WEBVIEW;
    if (saveData || reducedMotion || (mem > 0 && mem <= 4) || (cores > 0 && cores <= 4) ||
        (isMobile && isCnWebView && mem > 0 && mem <= 6))
      flags |= HOST_LOW_SPEC;
    if (postCrash || (mem > 0 && mem <= 3))
      flags |= HOST_SEVERE_MEM;

    const params = new URLSearchParams(location.search);
    const qParam = params.get('quality')?.toLowerCase() || '';
    const simParam = params.get('sim')?.toLowerCase() || '';
    const cpuBurnMs = Math.max(0, Math.min(200, Number(params.get('cpu_burn') || 0)));
    if (simParam === 'lowspec' || simParam === 'budget' || simParam === 'potato') {
      flags |= HOST_MOBILE | HOST_LOW_SPEC | HOST_CN_WEBVIEW;
      if (simParam === 'potato') flags |= HOST_SEVERE_MEM;
    }
    const qMap = { auto: 0, ultra: 1, high: 2, medium: 3, med: 3, low: 4, eco: 5, potato: 5 };
    const urlTier = Object.prototype.hasOwnProperty.call(qMap, qParam) ? qMap[qParam] : 0;

    return { flags, isMobile: isMobile || (flags & HOST_MOBILE) !== 0, isCnWebView, postCrash, urlTier, cpuBurnMs };
  }

  const host = detectHostProfile();
  document.body.classList.toggle('low-spec', host.isMobile || (host.flags !== 0));

  const setProgress = (f, stage, bytes) => {
    const pct = Math.max(0, Math.min(100, Math.round(f * 100)));
    $('progress-fill').style.width = `${pct}%`;
    $('progress-pct').textContent = `${pct}%`;
    if (stage !== undefined) $('loading-stage').textContent = stage;
    if (bytes !== undefined) $('loading-bytes').textContent = bytes;
  };
  const showError = (msg) => {
    $('loading-error').textContent = msg;
    $('loading-error').classList.add('visible');
    $('loading-stage').textContent = IS_ZH ? '无法启动 3D 预览' : 'Unable to start viewer';
  };
  const fmtMB = (b) => `${(b / 1048576).toFixed(1)} MB`;

  function showPerfBanner(html, { actionLabel, onAction, autoHideMs = 0 } = {}) {
    const box = $('perf-warn'), txt = $('perf-warn-text'), act = $('perf-warn-act');
    if (!box || !txt) return;
    if (perfBannerTimer) { clearTimeout(perfBannerTimer); perfBannerTimer = 0; }
    txt.innerHTML = html;
    if (act) {
      if (actionLabel && onAction) {
        act.textContent = actionLabel;
        act.onclick = onAction;
        act.hidden = false;
      } else {
        act.hidden = true;
        act.onclick = null;
      }
    }
    box.hidden = false;
    if (autoHideMs > 0) {
      perfBannerTimer = setTimeout(() => { box.hidden = true; perfBannerTimer = 0; }, autoHideMs);
    }
  }

  function hidePerfBanner() {
    if (perfBannerTimer) { clearTimeout(perfBannerTimer); perfBannerTimer = 0; }
    const box = $('perf-warn');
    if (box) box.hidden = true;
  }

  function buildControls() {
    if (IS_ZH && $('sw-warn-text')) {
      $('sw-warn-text').innerHTML =
        '<strong>检测到软件渲染（未开启 GPU 硬件加速）</strong> — 已自动启用流畅省电保护。建议在系统浏览器中打开并开启硬件加速以获得最佳帧率。';
    }
    const mkBtn = (label, { kbd, id, active, title, onClick, dataset } = {}) => {
      const b = document.createElement('button');
      b.className = active ? 'btn active' : 'btn';
      if (id) b.id = id;
      if (title) b.title = title;
      if (dataset) Object.assign(b.dataset, dataset);
      b.innerHTML = kbd ? `${label} <span class="kbd">${kbd}</span>` : label;
      if (onClick) b.addEventListener('click', onClick);
      return b;
    };
    CAM_PRESETS.forEach(([l, i, k]) => $('cam-presets').append(
      mkBtn(l, { title: `${l} (${k})`, onClick: () => { if (ready) { api.preset(i); refreshHud(); } } })
    ));
    MOODS.forEach((l, i) => $('mood-chips').append(
      mkBtn(`<span class="kbd">${i + 1}</span> ${l}`, { onClick: () => { if (ready) { api.mood(i); refreshHud(); } } })
    ));
    for (const [id, list] of [['cam-actions', CAM_ACTIONS], ['gesture-actions', GESTURE_ACTIONS], ['switch-grid', SWITCHES]])
      list.forEach(([label, key, kbd, bid, active]) => $(id).append(mkBtn(label, { kbd, id: bid, active, dataset: { key } })));
  }

  async function fetchBin(url, onBytes, retries = 3) {
    let lastErr;
    for (let attempt = 0; attempt < retries; attempt++) {
      let got = 0;
      try {
        const res = await fetch(url);
        if (!res.ok) throw new Error(`HTTP ${res.status} fetching ${url}`);
        if (!res.body?.getReader) {
          const buf = new Uint8Array(await res.arrayBuffer());
          onBytes(buf.byteLength);
          return buf;
        }
        const len = parseInt(res.headers.get('content-length') || '0', 10);
        const reader = res.body.getReader(), chunks = [];
        for (;;) {
          const { done, value } = await reader.read();
          if (done) break;
          chunks.push(value); got += value.byteLength; onBytes(value.byteLength);
        }
        const out = new Uint8Array(Math.max(len, got));
        let off = 0;
        for (let i = 0; i < chunks.length; i++) {
          out.set(chunks[i], off); off += chunks[i].byteLength; chunks[i] = null;
        }
        return off === out.byteLength ? out : out.subarray(0, off);
      } catch (err) {
        lastErr = err;
        if (got) onBytes(-got);
        if (attempt + 1 < retries) await new Promise((r) => setTimeout(r, 400 * (attempt + 1)));
      }
    }
    throw lastErr;
  }

  /* Streams large binary assets directly into WASM linear memory (saves ~135 MB peak JS RAM on mobile).
   * Supports transparent streaming gzip decompression via DecompressionStream when gzip=true. */
  async function fetchToWasm(url, hintLen, onBytes, { gzip = false, retries = 3 } = {}) {
    let lastErr, ptr = 0, cap = 0;
    const ensureCap = (need) => {
      if (need <= cap && ptr) return true;
      const next = Module._malloc(need);
      if (!next) return false;
      if (ptr) {
        if (cap > 0) Module.HEAPU8.copyWithin(next, ptr, ptr + cap);
        Module._free(ptr);
      }
      ptr = next; cap = need;
      return true;
    };
    for (let attempt = 0; attempt < retries; attempt++) {
      let got = 0, netGot = 0;
      try {
        const res = await fetch(url);
        if (!res.ok) throw new Error(`HTTP ${res.status} fetching ${url}`);
        const cl = parseInt(res.headers.get('content-length') || '0', 10);
        if (!ensureCap(Math.max(gzip ? 0 : cl, hintLen || 0, 65536)))
          throw new Error('Out of WebAssembly memory while loading character pack.');
        if (gzip && typeof DecompressionStream === 'function' && res.body?.pipeThrough) {
          let stream = res.body;
          if (typeof TransformStream === 'function') {
            stream = stream.pipeThrough(new TransformStream({
              transform(chunk, ctrl) { netGot += chunk.byteLength; onBytes(chunk.byteLength); ctrl.enqueue(chunk); },
            }));
          }
          const reader = stream.pipeThrough(new DecompressionStream('gzip')).getReader();
          for (;;) {
            const { done, value } = await reader.read();
            if (done) break;
            if (got + value.byteLength > cap) {
              if (!ensureCap(Math.max(got + value.byteLength, Math.round(cap * 1.25))))
                throw new Error('Out of WebAssembly memory while loading character pack.');
            }
            Module.HEAPU8.set(value, ptr + got);
            got += value.byteLength;
            if (typeof TransformStream !== 'function') {
              const est = Math.min(value.byteLength, Math.max(0, (cl || hintLen || 0) - netGot));
              if (est > 0) { netGot += est; onBytes(est); }
            }
          }
          return { ptr, len: got };
        }
        if (!res.body?.getReader) {
          const buf = new Uint8Array(await res.arrayBuffer());
          if (!ensureCap(buf.byteLength))
            throw new Error('Out of WebAssembly memory while loading character pack.');
          Module.HEAPU8.set(buf, ptr);
          netGot = buf.byteLength;
          onBytes(buf.byteLength);
          return { ptr, len: buf.byteLength };
        }
        const reader = res.body.getReader();
        for (;;) {
          const { done, value } = await reader.read();
          if (done) break;
          if (got + value.byteLength > cap) {
            if (!ensureCap(Math.max(got + value.byteLength, Math.round(cap * 1.25))))
              throw new Error('Out of WebAssembly memory while loading character pack.');
          }
          Module.HEAPU8.set(value, ptr + got);
          got += value.byteLength;
          netGot += value.byteLength;
          onBytes(value.byteLength);
        }
        return { ptr, len: got };
      } catch (err) {
        lastErr = err;
        if (netGot) onBytes(-netGot);
        if (/Out of WebAssembly memory/i.test(err?.message || '')) break;
        if (attempt + 1 < retries) await new Promise((r) => setTimeout(r, 400 * (attempt + 1)));
      }
    }
    if (ptr) Module._free(ptr);
    throw lastErr;
  }

  function downscaleImg(img, maxDim) {
    const w = img.naturalWidth || img.width, h = img.naturalHeight || img.height;
    const s = maxDim / Math.max(w, h);
    const c = document.createElement('canvas');
    c.width = Math.max(1, Math.round(w * s)); c.height = Math.max(1, Math.round(h * s));
    const ctx2d = c.getContext('2d');
    if (ctx2d) {
      ctx2d.imageSmoothingEnabled = true;
      ctx2d.imageSmoothingQuality = 'medium';
      ctx2d.drawImage(img, 0, 0, c.width, c.height);
    }
    return c;
  }

  async function decodeTexSource(blob, tw, th, maxDim) {
    if (typeof createImageBitmap === 'function') {
      try {
        const opts = { imageOrientation: 'flipY', premultiplyAlpha: 'none', colorSpaceConversion: 'none' };
        let scaled = false;
        if (maxDim > 0 && tw > 0 && th > 0 && Math.max(tw, th) > maxDim) {
          const s = maxDim / Math.max(tw, th);
          opts.resizeWidth = Math.max(1, Math.round(tw * s));
          opts.resizeHeight = Math.max(1, Math.round(th * s));
          opts.resizeQuality = 'medium';
          scaled = true;
        }
        const bmp = await createImageBitmap(blob, opts);
        if (!scaled && maxDim > 0 && Math.max(bmp.width, bmp.height) > maxDim) {
          const s = maxDim / Math.max(bmp.width, bmp.height);
          const sbmp = await createImageBitmap(blob, {
            ...opts,
            resizeWidth: Math.max(1, Math.round(bmp.width * s)),
            resizeHeight: Math.max(1, Math.round(bmp.height * s)),
            resizeQuality: 'medium',
          });
          bmp.close();
          return { src: sbmp, flipY: false, scaled: true, close: () => sbmp.close() };
        }
        return { src: bmp, flipY: false, scaled, close: () => bmp.close() };
      } catch {}
    }
    const img = await loadImgFromBlob(blob);
    const iw = img.naturalWidth || img.width || 0, ih = img.naturalHeight || img.height || 0;
    if (maxDim > 0 && Math.max(iw, ih) > maxDim) {
      const small = downscaleImg(img, maxDim);
      img.src = '';
      return { src: small, flipY: true, scaled: true, close: () => { small.width = small.height = 0; } };
    }
    return { src: img, flipY: true, scaled: false, close: () => { img.src = ''; } };
  }

  function loadImgFromBlob(blob) {
    return new Promise((resolve, reject) => {
      const url = URL.createObjectURL(blob), img = new Image();
      img.decoding = 'async';
      img.onload = () => { URL.revokeObjectURL(url); resolve(img); };
      img.onerror = () => { URL.revokeObjectURL(url); reject(new Error('Image decode failed')); };
      img.src = url;
    });
  }

  function syncCanvasSize() {
    const rect = canvas.getBoundingClientRect();
    const cssW = Math.max(1, rect.width), cssH = Math.max(1, rect.height);
    const tier = api ? api.getTier() : (host.flags & (HOST_LOW_SPEC | HOST_SEVERE_MEM) ? 5 : (host.isMobile ? 4 : 0));
    const maxDpr = (api?.maxDpr?.() > 0.25 ? api.maxDpr() : TIER_DPR[tier]) || (host.isMobile ? 1.0 : 2.0);
    const maxPx = api?.maxPixels ? api.maxPixels() : (TIER_MAX_PX[tier] || 0);
    let baseDpr = Math.min(window.devicePixelRatio || 1, maxDpr);
    if (maxPx > 0 && (cssW * baseDpr) * (cssH * baseDpr) > maxPx) {
      baseDpr = Math.sqrt(maxPx / (cssW * cssH));
    }
    const dpr = Math.max(0.60, baseDpr * drsScale);
    const w = Math.max(1, Math.round(cssW * dpr)), h = Math.max(1, Math.round(cssH * dpr));
    if (canvas.width !== w || canvas.height !== h) {
      canvas.width = w; canvas.height = h;
      if (ready) api.resize(w, h);
    }
    return { w, h };
  }

  function refreshGpu() {
    if (!ready) return;
    const tier = api.getTier();
    $('tier-badge').textContent = TIERS[tier] || 'Auto';
    document.body.classList.toggle('low-spec', host.isMobile || tier >= 4);
    const info = api.gpuInfo() || 'WebGL2 Active';
    const drsTxt = drsScale < 0.99 ? ` | DRS ${Math.round(drsScale * 100)}%` : '';
    $('gpu-info').textContent = info + texStat + drsTxt;
    const isSw = api.isSoftware ? !!api.isSoftware() : SW_RE.test(info);
    const warn = $('sw-warn');
    if (warn) warn.hidden = !isSw || swWarnDismissed;
  }

  function refreshHud() {
    if (!ready || document.hidden) return;
    const fps = api.fps();
    const fpsTxt = fps > 0.5 ? `${Math.round(fps)} FPS` : '-- FPS';
    if (fpsTxt !== lastFpsTxt) {
      lastFpsTxt = fpsTxt;
      $('fps-badge').textContent = fpsTxt;
    }
    const st = api.status();
    if (!st || st === lastStatusTxt) return;
    lastStatusTxt = st;
    $('status-line').textContent = st;
    const low = st.toLowerCase();
    isPaused = low.includes('paused');
    const sync = (id, cond) => $(id)?.classList.toggle('active', !!cond);
    sync('btn-look', low.includes('| look on'));
    sync('btn-auto-blink', low.includes('| blinks auto'));
    sync('btn-follow', low.includes('| follow on'));
    sync('btn-mouth', low.includes('| mouth test'));
    sync('btn-sk-hand', low.includes('skirt hand on'));
    sync('btn-sk-fore', low.includes('forearm on'));
    sync('btn-eye-sq', low.includes('eye squash on'));
    sync('btn-eye-gl', low.includes('glance on'));
    sync('btn-face', !low.includes('| face off'));
    sync('btn-pause', isPaused);
  }

  function applyTierSelection(tierVal) {
    userTier = tierVal;
    tierSelect.value = String(tierVal);
    lowFpsStreak = 0; highFpsStreak = 0; drsScale = 1.0;
    watchdogCooldownUntil = performance.now() + 2000;
    if (!ready) return;
    api.setTier(tierVal);
    syncCanvasSize();
    refreshGpu();
  }

  /* 60 FPS governor: auto-steps down tiers in Auto mode, then smoothly uses Dynamic Resolution Scaling (DRS)
   * on Eco to hold consistent 60 FPS without stripping Robin's anime outlines or capping to 30 FPS. */
  function checkPerformanceGuardrail() {
    if (!ready || document.hidden || isPaused) { lowFpsStreak = 0; highFpsStreak = 0; return; }
    const now = performance.now();
    if (now < watchdogCooldownUntil) return;
    const curTier = api.getTier();
    const fps = api.fps();
    if (fps <= 0.5) return;

    if (curTier === 5 && (userTier === 0 || userTier === 5)) {
      /* Eco 60 FPS governor: smoothly adapt internal resolution to hold consistent 60 FPS */
      if (fps < 53.0 && drsScale > 0.68) {
        highFpsStreak = 0;
        if (++lowFpsStreak >= 2) {
          lowFpsStreak = 0;
          const step = fps < 40.0 ? 0.85 : 0.92;
          drsScale = Math.max(0.68, +(drsScale * step).toFixed(2));
          watchdogCooldownUntil = now + 700;
          syncCanvasSize();
          refreshGpu();
        }
      } else if (fps >= 58.0 && drsScale < 1.0) {
        lowFpsStreak = 0;
        if (++highFpsStreak >= 8) {
          highFpsStreak = 0;
          drsScale = Math.min(1.0, +(drsScale * 1.06).toFixed(2));
          watchdogCooldownUntil = now + 1500;
          syncCanvasSize();
          refreshGpu();
        }
      } else {
        if (lowFpsStreak > 0) lowFpsStreak--;
        if (highFpsStreak > 0) highFpsStreak--;
      }
    } else if (userTier === 0 && curTier < 5) {
      if (fps < 48.0) {
        if (++lowFpsStreak >= 4) {
          const nextTier = Math.min(5, curTier + 1);
          lowFpsStreak = 0; highFpsStreak = 0; drsScale = 1.0;
          watchdogCooldownUntil = now + 1800;
          api.setTier(nextTier);
          syncCanvasSize();
          refreshGpu();
          if (!perfWarnDismissed) {
            const tName = TIERS[nextTier] || 'Eco';
            showPerfBanner(
              IS_ZH
                ? `<strong>已自动切换至 ${tName} 60 FPS 流畅模式</strong> — 保留卡通描边与动作流畅度，降低 GPU 开销。`
                : `<strong>Auto-switched to ${tName} (60 FPS)</strong> — Lowered GPU overhead while preserving anime outlines.`,
              { autoHideMs: 5500 }
            );
          }
        }
      } else if (lowFpsStreak > 0) {
        lowFpsStreak--;
      }
    } else if (curTier < 5 && !perfWarnDismissed) {
      if (fps < 24.0) {
        if (++lowFpsStreak >= 6) {
          lowFpsStreak = 0;
          watchdogCooldownUntil = now + 15000;
          showPerfBanner(
            IS_ZH
              ? '<strong>当前画质负载过高</strong> — 帧率持续偏低，建议切换至 60 FPS 流畅模式。'
              : '<strong>High hardware load detected</strong> — Low sustained FPS; switch to Eco for 60 FPS.',
            {
              actionLabel: IS_ZH ? '切换流畅模式 (Eco)' : 'Switch to Eco',
              onAction: () => { hidePerfBanner(); applyTierSelection(5); },
            }
          );
        }
      } else if (lowFpsStreak > 0) {
        lowFpsStreak--;
      }
    }
  }

  function stepGesture(dir) {
    const n = gestureSelect.options.length;
    if (n > 0) gestureSelect.selectedIndex = (gestureSelect.selectedIndex + dir + n) % n;
  }

  function bindControls() {
    const setDrawer = (open) => { drawer.classList.toggle('collapsed', !open); drawerToggle.setAttribute('aria-expanded', String(open)); };
    drawerToggle.addEventListener('click', () => setDrawer(drawer.classList.contains('collapsed')));
    if (window.innerWidth >= 1024 && !host.isMobile) setDrawer(true);

    $('sw-warn-close')?.addEventListener('click', () => {
      swWarnDismissed = true;
      const warn = $('sw-warn');
      if (warn) warn.hidden = true;
    });
    $('perf-warn-close')?.addEventListener('click', () => {
      perfWarnDismissed = true;
      hidePerfBanner();
    });

    const syncVisibility = () => { if (api?.setHidden) api.setHidden(document.hidden ? 1 : 0); };
    document.addEventListener('visibilitychange', syncVisibility);
    window.addEventListener('pagehide', () => api?.setHidden?.(1));
    window.addEventListener('pageshow', syncVisibility);

    document.querySelectorAll('[data-key]').forEach((btn) => btn.addEventListener('click', () => {
      if (!ready) return;
      const k = btn.dataset.key, code = K[k];
      if (!code) return;
      api.key(code, 0);
      if (k === 'LEFT' || k === 'RIGHT') stepGesture(k === 'RIGHT' ? 1 : -1);
      if (TOGGLE_KEYS.has(k)) {
        btn.classList.toggle('active');
        if (k === 'J' && btn.classList.contains('active')) $('btn-sk-hand')?.classList.add('active');
      }
      refreshHud();
    }));

    gestureSelect.addEventListener('change', () => { if (ready) { api.selectGesture(+gestureSelect.value); refreshHud(); } });
    $('btn-play-2s').addEventListener('click', () => { if (ready) { api.playGesture(0); refreshHud(); } });
    $('btn-play-hold').addEventListener('click', () => { if (ready) { api.playGesture(1); refreshHud(); } });
    tierSelect.addEventListener('change', () => {
      hidePerfBanner();
      applyTierSelection(+tierSelect.value);
    });

    /* Mouse: Left orbit, Right/Middle pan, Wheel zoom */
    let drag = 0, lx = 0, ly = 0;
    canvas.addEventListener('contextmenu', (e) => e.preventDefault());
    canvas.addEventListener('mousedown', (e) => {
      if (!ready) return;
      drag = e.button === 0 ? 1 : (e.button === 1 || e.button === 2 ? 2 : 0);
      if (drag) { lx = e.clientX; ly = e.clientY; e.preventDefault(); }
    });
    window.addEventListener('mousemove', (e) => {
      if (!ready || !drag) return;
      const dx = e.clientX - lx, dy = e.clientY - ly; lx = e.clientX; ly = e.clientY;
      drag === 1 ? api.orbit(dx, dy) : api.pan(dx, dy, Math.max(1, canvas.clientHeight));
    });
    window.addEventListener('mouseup', () => { drag = 0; });
    canvas.addEventListener('wheel', (e) => {
      if (!ready) return;
      e.preventDefault();
      const d = -e.deltaY * (e.deltaMode === 1 ? 32 : e.deltaMode === 2 ? 300 : 1);
      api.zoom(Math.max(-4, Math.min(4, d / 120)));
    }, { passive: false });

    /* Touch: 1-finger orbit, 2-finger pinch zoom & drag pan */
    let tMode = 0, px = 0, py = 0, pDist = 0;
    const tMetrics = (t) => ({
      mx: (t[0].clientX + t[1].clientX) * 0.5, my: (t[0].clientY + t[1].clientY) * 0.5,
      dist: Math.hypot(t[1].clientX - t[0].clientX, t[1].clientY - t[0].clientY),
    });
    const resetTouch = (t, wasPinch) => {
      if (!t.length) tMode = 0;
      else if (t.length === 1) {
        if (wasPinch) { tMode = 3; return; }
        tMode = 1; px = t[0].clientX; py = t[0].clientY;
      } else { tMode = 2; ({ mx: px, my: py, dist: pDist } = tMetrics(t)); }
    };
    canvas.addEventListener('touchstart', (e) => { if (ready) { e.preventDefault(); resetTouch(e.targetTouches, false); } }, { passive: false });
    canvas.addEventListener('touchmove', (e) => {
      if (!ready) return;
      e.preventDefault();
      const t = e.targetTouches;
      if (t.length === 1 && tMode === 1) {
        const { clientX: x, clientY: y } = t[0];
        api.orbit(x - px, y - py); px = x; py = y;
      } else if (t.length >= 2) {
        const m = tMetrics(t);
        if (tMode === 2) {
          const dx = m.mx - px, dy = m.my - py, dd = m.dist - pDist;
          if (Math.abs(dx) > 0.1 || Math.abs(dy) > 0.1) api.pan(dx, dy, Math.max(1, canvas.clientHeight));
          if (Math.abs(dd) > 0.25) api.zoom(dd * 0.015);
        }
        tMode = 2; px = m.mx; py = m.my; pDist = m.dist;
      }
    }, { passive: false });
    canvas.addEventListener('touchend', (e) => resetTouch(e.targetTouches, tMode === 2 || tMode === 3), { passive: false });
    canvas.addEventListener('touchcancel', (e) => resetTouch(e.targetTouches, false), { passive: false });

    /* Keyboard */
    const CODE = {
      F1: K.F1, F2: K.F2, F3: K.F3, F4: K.F4, Home: K.HOME, Space: K.SPACE,
      ArrowLeft: K.LEFT, ArrowRight: K.RIGHT, Enter: K.ENTER, NumpadEnter: K.ENTER, Backspace: K.BACKSPACE,
    };
    for (const c of '01234567') CODE[`Digit${c}`] = CODE[`Numpad${c}`] = K[c];
    for (const c of 'RGTUXILBFAMPHJKO') CODE[`Key${c}`] = K[c];
    window.addEventListener('keydown', (e) => {
      if (!ready || e.ctrlKey || e.metaKey || e.altKey) return;
      const tag = document.activeElement?.tagName;
      if (tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT') {
        if (e.code === 'Escape') document.activeElement.blur();
        return;
      }
      const rk = CODE[e.code];
      if (!rk) return;
      e.preventDefault();
      api.key(rk, e.shiftKey ? 1 : 0);
      if (rk === K.LEFT || rk === K.RIGHT) stepGesture(rk === K.RIGHT ? 1 : -1);
      refreshHud();
    });
  }

  async function boot() {
    buildControls();
    const probe = document.createElement('canvas').getContext('webgl2');
    if (!probe)
      return showError(IS_ZH
        ? '当前浏览器不支持或未开启 WebGL2，请切换至系统自带浏览器或 Chrome/Edge 并开启硬件加速。'
        : 'WebGL2 is not available. Enable hardware acceleration or open in your system browser.');
    try {
      const dbg = probe.getExtension('WEBGL_debug_renderer_info');
      const ren = String((dbg && probe.getParameter(dbg.UNMASKED_RENDERER_WEBGL)) || probe.getParameter(probe.RENDERER) || '');
      if (SW_RE.test(ren)) host.flags |= HOST_SOFTWARE;
    } catch {}
    probe.getExtension('WEBGL_lose_context')?.loseContext();
    if (typeof createRobinModule !== 'function')
      return showError('robin.js failed to load. Build WebAssembly with build_web.sh first.');
    const ver = window.__ROBIN_VER__ ? `?v=${encodeURIComponent(window.__ROBIN_VER__)}` : '';
    setProgress(0.02, IS_ZH ? '正在加载 WebAssembly 引擎...' : 'Loading WebAssembly runtime & manifest...', '');

    let manifest;
    try {
      [Module, manifest] = await Promise.all([
        createRobinModule({
          canvas,
          locateFile: (p) => `${p}${ver}`,
          print: (t) => console.log('[Robin]', t),
          printErr: (t) => console.error('[Robin]', t),
        }),
        fetch(`assets/manifest.json${ver}`).then((r) => { if (!r.ok) throw new Error(`HTTP ${r.status}`); return r.json(); }),
      ]);
    } catch (err) { return showError(`Initialization failed: ${err.message}`); }

    const cw = (fn, ret, args = []) => Module.cwrap(`robin_web_${fn}`, ret, args);
    api = {
      setHostFlags: Module._robin_web_set_host_flags ? cw('set_host_flags',null,['number']) : null,
      setHidden: Module._robin_web_set_hidden ? cw('set_hidden',null,['number']) : null,
      init: cw('init','number',['number','number','number','number','number','number']),
      texCount: cw('tex_count','number'), texFile: cw('tex_file','string',['number']),
      texIsSrgb: cw('tex_is_srgb','number',['number']),
      uploadTexImg: cw('upload_tex_img','number',['number','number']),
      setContextLost: cw('set_context_lost',null,['number']),
      resize: cw('resize',null,['number','number']), setTier: cw('set_tier',null,['number']),
      getTier: cw('get_tier','number'),
      maxDpr: Module._robin_web_max_dpr ? cw('max_dpr','number') : null,
      maxPixels: Module._robin_web_max_pixels ? cw('max_pixels','number') : null,
      maxTexDim: Module._robin_web_max_tex_dim ? cw('max_tex_dim','number') : null,
      targetFps: Module._robin_web_target_fps ? cw('target_fps','number') : null,
      isSoftware: Module._robin_web_is_software ? cw('is_software','number') : null,
      gpuInfo: cw('gpu_info','string'), orbit: cw('orbit',null,['number','number']),
      pan: cw('pan',null,['number','number','number']), zoom: cw('zoom',null,['number']),
      key: cw('key',null,['number','number']), preset: cw('preset',null,['number']),
      mood: cw('mood',null,['number']), gestureCount: cw('gesture_count','number'),
      gestureName: cw('gesture_name','string',['number']), selectGesture: cw('select_gesture',null,['number']),
      playGesture: cw('play_gesture',null,['number']), status: cw('status','string'), fps: cw('fps','number'),
    };

    if (api.setHostFlags) api.setHostFlags(host.flags);
    if (host.postCrash) {
      userTier = 5;
      tierSelect.value = '5';
      api.setTier(5);
    } else if (host.urlTier > 0) {
      userTier = host.urlTier;
      tierSelect.value = String(host.urlTier);
      api.setTier(host.urlTier);
    }

    canvas.addEventListener('webglcontextlost', (e) => {
      e.preventDefault();
      api.setContextLost(1);
      sSet('robin_ctx_lost', String(Date.now()));
      $('loading').classList.remove('hidden');
      const reloads = Number(sGet('robin_ctx_reloads') || 0);
      if (reloads >= 1) {
        showError(IS_ZH
          ? '设备显存不足导致图形上下文多次中断，请关闭后台网页/应用后刷新重试。'
          : 'Graphics memory exhausted repeatedly. Close background apps/tabs and reload to retry in Eco mode.');
      } else {
        setProgress(1, IS_ZH ? '显存不足，正在以省电模式恢复...' : 'Graphics context paused — restoring in Eco mode...', '');
      }
    });
    canvas.addEventListener('webglcontextrestored', () => {
      const reloads = Number(sGet('robin_ctx_reloads') || 0);
      if (reloads < 1) {
        sSet('robin_ctx_reloads', String(reloads + 1));
        location.reload();
      }
    });

    const packFile = manifest.pack?.file || 'robin.pack', sideFile = manifest.sidecar?.file || 'look.side';
    const packGzFile = (typeof DecompressionStream === 'function' && manifest.pack?.gz_file) ? manifest.pack.gz_file : '';
    const texMap = manifest.textures || {};
    const texEntries = Object.entries(texMap);
    const packHint = manifest.pack?.bytes || 67701376;
    const packNetBytes = (packGzFile && manifest.pack?.gz_bytes) ? manifest.pack.gz_bytes : packHint;
    const totalBytes = packNetBytes + (manifest.sidecar?.bytes || 0) +
      texEntries.reduce((s, [, info]) => s + (info.webp_bytes || 0), 0) || 72 * 1048576;
    let loaded = 0, packAlloc, sideBytes;
    const dlLabel = IS_ZH ? '正在下载角色资源包...' : 'Downloading character pack...';
    const onBytes = (n) => {
      loaded += n;
      setProgress(0.05 + Math.min(1, loaded / totalBytes) * 0.78, dlLabel, `${fmtMB(loaded)} / ${fmtMB(totalBytes)}`);
    };
    const fetchPack = async () => {
      if (packGzFile) {
        try {
          return await fetchToWasm(`assets/${packGzFile}`, packHint, onBytes, { gzip: true, retries: 2 });
        } catch (err) {
          console.warn('Gzip pack fetch failed, falling back to raw pack:', err);
        }
      }
      return fetchToWasm(`assets/${packFile}`, packHint, onBytes);
    };
    try {
      [packAlloc, sideBytes] = await Promise.all([
        fetchPack(),
        fetchBin(`assets/${sideFile}`, onBytes),
      ]);
    } catch (err) { return showError(`Asset download failed: ${err.message}`); }

    /* Kick off first batch of WebP texture fetches while WebGL2/shaders/skeleton initialize */
    const prefetchConc = (host.flags & HOST_SEVERE_MEM) ? 2 : 4;
    const warmTex = new Map();
    for (let i = 0; i < Math.min(prefetchConc, texEntries.length); i++) {
      const [key, info] = texEntries[i];
      const webpRel = info?.webp || key.replace(/\.rtex$/i, '.webp');
      warmTex.set(webpRel, fetchBin(`assets/${webpRel}`, onBytes));
    }

    setProgress(0.84, IS_ZH ? '正在初始化 WebGL2 渲染器与骨骼...' : 'Initializing WebGL2 renderer & skeleton...', '');
    const initSize = syncCanvasSize();
    const packPtr = packAlloc.ptr, packLen = packAlloc.len;
    const sideLen = sideBytes.byteLength, sidePtr = Module._malloc(sideLen);
    if (!sidePtr) {
      Module._free(packPtr);
      return showError('Out of WebAssembly memory while loading look sidecar.');
    }
    Module.HEAPU8.set(sideBytes, sidePtr);
    sideBytes = null;
    const rc = api.init(packPtr, packLen, sidePtr, sideLen, initSize.w, initSize.h);
    Module._free(sidePtr);
    if (rc !== 0) { Module._free(packPtr); return showError(`Renderer init failed (code ${rc}). Check console.`); }

    /* Bounded-concurrency prefetch + proactive downscale on Low/Eco/low-RAM mobile devices */
    const nTex = api.texCount();
    const maxTexDim = api.maxTexDim ? api.maxTexDim() : (api.getTier() >= 4 ? 1024 : 4096);
    const texSlots = Array.from({ length: nTex }, (_, i) => {
      const key = api.texFile(i), srgb = api.texIsSrgb(i), meta = texMap[key];
      const webpRel = meta?.webp || key.replace(/\.rtex$/i, '.webp');
      const warm = warmTex.get(webpRel) || null;
      if (warm) warmTex.delete(webpRel);
      return { i, key, srgb, tw: meta?.width || 0, th: meta?.height || 0, url: `assets/${webpRel}`, promise: warm };
    });
    let nextPrefetch = 0;
    const pumpPrefetch = () => {
      while (nextPrefetch < nTex) {
        const idx = nextPrefetch++;
        if (!texSlots[idx].promise) texSlots[idx].promise = fetchBin(texSlots[idx].url, onBytes);
        if (nextPrefetch - texDoneIdx >= prefetchConc) break;
      }
    };
    let texOk = 0, texDoneIdx = 0, scaledCnt = 0;
    pumpPrefetch();

    for (let i = 0; i < nTex; i++) {
      texDoneIdx = i;
      pumpPrefetch();
      const slot = texSlots[i];
      setProgress(0.85 + (0.14 * (i + 1)) / Math.max(1, nTex),
        IS_ZH ? `正在加载贴图 (${i + 1}/${nTex})...` : `Loading textures (${i + 1}/${nTex})...`, slot.key);
      try {
        const bytes = await slot.promise;
        slot.promise = null;
        const blob = new Blob([bytes], { type: 'image/webp' });
        let dec = await decodeTexSource(blob, slot.tw, slot.th, maxTexDim);
        window.__robinUploadImg = dec.src;
        window.__robinUploadFlipY = dec.flipY;
        let urc = api.uploadTexImg(i, slot.srgb);
        let didScale = dec.scaled;
        dec.close();
        if (urc !== 0) {
          dec = await decodeTexSource(blob, slot.tw, slot.th, Math.min(maxTexDim > 0 ? maxTexDim : 1024, 512));
          window.__robinUploadImg = dec.src;
          window.__robinUploadFlipY = dec.flipY;
          urc = api.uploadTexImg(i, slot.srgb);
          didScale = true;
          dec.close();
        }
        window.__robinUploadImg = null;
        if (urc === 0) { texOk++; if (didScale) scaledCnt++; }
        else console.error(`Texture GL upload failed (${slot.key}, rc=${urc})`);
      } catch (err) {
        slot.promise = null;
        window.__robinUploadImg = null;
        console.error(`Texture upload error (${slot.key}):`, err);
      }
    }
    texStat = ` | ${texOk}/${nTex} tex${scaledCnt > 0 ? ` (${maxTexDim}px cap)` : ''}`;

    /* Clear crash counter once a clean boot finishes */
    sDel('robin_ctx_reloads');
    if (host.postCrash) {
      sDel('robin_ctx_lost');
      showPerfBanner(
        IS_ZH
          ? '<strong>已以流畅省电模式 (Eco) 恢复</strong> — 显存保护已开启，防止浏览器闪退。'
          : '<strong>Recovered in Eco Mode</strong> — Low-memory protection is active to prevent crashes.',
        { autoHideMs: 7000 }
      );
    }

    ready = true;
    if (api.setHidden) api.setHidden(document.hidden ? 1 : 0);
    syncCanvasSize();
    gestureSelect.innerHTML = Array.from({ length: api.gestureCount() }, (_, i) =>
      `<option value="${i}">${api.gestureName(i) || `Gesture ${i + 1}`}</option>`
    ).join('');
    refreshGpu(); refreshHud(); bindControls();

    let resizeRaf = 0;
    const scheduleResize = () => {
      if (resizeRaf) return;
      resizeRaf = requestAnimationFrame(() => { resizeRaf = 0; syncCanvasSize(); });
    };
    new ResizeObserver(scheduleResize).observe(canvas);
    window.addEventListener('resize', scheduleResize);

    watchdogCooldownUntil = performance.now() + 1200;
    if (host.cpuBurnMs > 0) {
      const burnStep = () => {
        if (!document.hidden && !isPaused) {
          const tEnd = performance.now() + host.cpuBurnMs;
          while (performance.now() < tEnd) {}
        }
        requestAnimationFrame(burnStep);
      };
      requestAnimationFrame(burnStep);
    }
    setInterval(refreshHud, 250);
    setInterval(checkPerformanceGuardrail, 350);
    setProgress(1, IS_ZH ? '就绪' : 'Ready', '');
    requestAnimationFrame(() => $('loading').classList.add('hidden'));
  }

  window.addEventListener('DOMContentLoaded', boot);
})();
