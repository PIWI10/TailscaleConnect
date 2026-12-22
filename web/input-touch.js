import { installerClavier } from './tsconnect-clavier.js';

const clamp = (n) => Math.max(0, Math.min(1, n));

export function trackpadGain(frameWidth, stepPx) {
  if (!Number.isFinite(frameWidth) || !Number.isFinite(stepPx)) return 1;
  const maxGain = 1 + 0.45 * clamp((frameWidth - 450) / 650);
  return 1 + (maxGain - 1) * clamp((stepPx - 3) / 9);
}

export function installTouchInput({
  stage,
  zoom,
  touchViewer,
  touchCursor,
  softKeyboard,
  mode,
  state,
  modifiers,
  pointAt,
  pointer,
  send,
  transmit,
  emitKey,
  enqueue,
  paste,
  keyTap,
  clearLatched,
  consumeLatched,
  releaseLatchedCodes,
  onBeforePaste,
  onRemoteClipboardAction,
  getHost,
}) {
  const { latched } = state;
  const mouseDock = document.getElementById('mouseDock');
  const statsHud = document.getElementById('statsHud');
  let dockRect = null;
  let hudRect = null;
  const invalidateDockRect = () => { dockRect = null; };
  const invalidateHudRect = () => { hudRect = null; };
  if (mouseDock) {
    window.addEventListener('resize', invalidateDockRect, { passive: true });
    window.visualViewport?.addEventListener('resize', invalidateDockRect, { passive: true });
    new MutationObserver(invalidateDockRect).observe(mouseDock, { attributes: true, attributeFilter: ['hidden', 'aria-hidden'] });
  }
  if (statsHud) {
    window.addEventListener('resize', invalidateHudRect, { passive: true });
    window.visualViewport?.addEventListener('resize', invalidateHudRect, { passive: true });
    new MutationObserver(invalidateHudRect).observe(statsHud, {
      attributes: true,
      attributeFilter: ['hidden'],
      childList: true,
      subtree: true,
      characterData: true,
    });
  }

  function updateHudAvoidance(cx, cy) {
    if (!statsHud || statsHud.hidden) return;
    if (!hudRect) hudRect = statsHud.getBoundingClientRect();
    const pad = 12;
    const near =
      cx >= hudRect.left - pad &&
      cx <= hudRect.right + pad &&
      cy >= hudRect.top - pad &&
      cy <= hudRect.bottom + pad;
    statsHud.classList.toggle('cursor-near', near);
  }

  let clickPulseTimer = null;
  let hardwarePointer = false;
  function onHardwarePointer(event) {
    if (event.pointerType === 'mouse' && !hardwarePointer) {
      hardwarePointer = true;
      renderCursor();
    }
  }
  if (touchViewer) {
    window.addEventListener('pointermove', onHardwarePointer, { passive: true });
    window.addEventListener('pointerdown', onHardwarePointer, { passive: true });
  }
  function renderCursor() {
    if (!touchCursor) return;
    const { frame, viewport } = zoom;
    const visible = Boolean(touchViewer && !hardwarePointer && mode() !== 'direct' && frame && viewport);
    touchCursor.hidden = !visible;
    if (!visible) {
      mouseDock?.classList.remove('cursor-under');
      if (touchViewer) statsHud?.classList.remove('cursor-near');
      return;
    }
    const x = frame.left - viewport.left + state.pos.x * frame.width;
    const y = frame.top - viewport.top + state.pos.y * frame.height;
    const z = zoom.scale || 1;
    const cursorScale = 0.42 + 0.58 * Math.min(1, Math.max(0, (z - 1) / 2));
    touchCursor.style.transform =
      'translate3d(' + x.toFixed(1) + 'px,' + y.toFixed(1) + 'px,0) scale(' + cursorScale.toFixed(3) + ')';
    if (mouseDock && !mouseDock.hidden && !mouseDock.classList.contains('dock-hidden')) {
      if (!dockRect) dockRect = mouseDock.getBoundingClientRect();
      const r = dockRect;
      const cx = viewport.left + x;
      const cy = viewport.top + y;
      let under = cx >= r.left && cx <= r.right && cy >= r.top && cy <= r.bottom;
      if (under) {
        // Clip hit area to the 76px top corner radius.
        const rx = Math.min(76, r.width / 2);
        const ry = Math.min(76, r.height);
        if (cy < r.top + ry) {
          const leftCx = r.left + rx;
          const rightCx = r.right - rx;
          const archCy = r.top + ry;
          if (cx < leftCx) {
            const dx = (cx - leftCx) / rx;
            const dy = (cy - archCy) / ry;
            under = dx * dx + dy * dy <= 1;
          } else if (cx > rightCx) {
            const dx = (cx - rightCx) / rx;
            const dy = (cy - archCy) / ry;
            under = dx * dx + dy * dy <= 1;
          }
        }
      }
      mouseDock.classList.toggle('cursor-under', under);
    } else {
      mouseDock?.classList.remove('cursor-under');
    }
    updateHudAvoidance(viewport.left + x, viewport.top + y);
    if (state.buttons !== 0) {
      clearTimeout(clickPulseTimer);
      touchCursor.classList.add('pressed');
    } else if (!clickPulseTimer) {
      touchCursor.classList.remove('pressed');
    }
  }

  function pulseCursorClick() {
    if (!touchCursor || touchCursor.hidden) return;
    clearTimeout(clickPulseTimer);
    touchCursor.classList.add('pressed');
    clickPulseTimer = setTimeout(() => {
      clickPulseTimer = null;
      if (state.buttons === 0) touchCursor.classList.remove('pressed');
    }, 95);
  }
  if (touchViewer && 'onChange' in zoom) zoom.onChange = renderCursor;

  let gesture;
  let holdTimer;
  function clampCursorToViewport() {
    const { frame, viewport } = zoom;
    if (!frame || !viewport) return;
    const left = Math.max(0, (viewport.left - frame.left) / frame.width);
    const right = Math.min(1, (viewport.right - frame.left) / frame.width);
    const top = Math.max(0, (viewport.top - frame.top) / frame.height);
    const bottom = Math.min(1, (viewport.bottom - frame.top) / frame.height);
    state.pos = {
      x: Math.max(left, Math.min(right, state.pos.x)),
      y: Math.max(top, Math.min(bottom, state.pos.y)),
    };
    renderCursor();
  }

  function moveTrackpad(dx, dy) {
    const { frame, viewport } = zoom;
    if (!frame || !viewport) return;
    const g = trackpadGain(frame.width, Math.hypot(dx, dy));
    state.pos = {
      x: clamp(state.pos.x + (dx * g) / frame.width),
      y: clamp(state.pos.y + (dy * g) / frame.height),
    };
    if (zoom.isZoomed && (dx || dy)) {
      const sx = frame.left + frame.width * state.pos.x;
      const sy = frame.top + frame.height * state.pos.y;
      const margin = Math.min(32, viewport.width * 0.12, viewport.height * 0.12);
      let panX = 0,
        panY = 0;
      if (sx < viewport.left + margin) panX = viewport.left + margin - sx;
      else if (sx > viewport.right - margin) panX = viewport.right - margin - sx;
      if (sy < viewport.top + margin) panY = viewport.top + margin - sy;
      else if (sy > viewport.bottom - margin) panY = viewport.bottom - margin - sy;
      if (panX || panY) zoom.panBy(panX, panY);
    }
    renderCursor();
  }

  function center(touches) {
    let x = 0,
      y = 0;
    for (const t of touches) {
      x += t.clientX;
      y += t.clientY;
    }
    return { x: x / touches.length, y: y / touches.length };
  }

  function span(touches) {
    return Math.hypot(
      touches[1].clientX - touches[0].clientX,
      touches[1].clientY - touches[0].clientY,
    );
  }

  function endDrag() {
    if (gesture?.drag) pointer('up', 0, modifiers());
    clearTimeout(holdTimer);
  }

  stage.addEventListener(
    'touchstart',
    (event) => {
      if (!touchViewer || !zoom.frame) return;
      if (hardwarePointer) {
        hardwarePointer = false;
        renderCursor();
      }
      if (event.cancelable) event.preventDefault();
      endDrag();
      const touches = event.targetTouches;
      const count = touches.length;
      if (!count) return;
      const p = center(touches);
      const direct = mode() === 'direct' && !state.buttons;
      if (document.activeElement !== softKeyboard) stage.focus({ preventScroll: true });
      gesture = { count, last: p, start: p, direct, moved: false, drag: false };
      if (count >= 3) {
        gesture.kind = 'pan';
      } else if (count === 2) {
        gesture.kind = 'pair';
        gesture.span = span(touches);
        gesture.startSpan = gesture.span;
        gesture.target = direct ? pointAt(p.x, p.y) : state.pos;
        if (gesture.target) state.pos = gesture.target;
      } else if (direct) {
        const target = pointAt(p.x, p.y);
        if (target) state.pos = target;
        else gesture = null;
      } else {
        moveTrackpad(0, 0);
        pointer('move', 0, modifiers());
        if (!state.buttons) {
          holdTimer = setTimeout(() => {
            if (!gesture) return;
            gesture.drag = true;
            pointer('down', 0, modifiers());
          }, 480);
        }
      }
    },
    { passive: false },
  );

  stage.addEventListener(
    'touchmove',
    (event) => {
      if (!gesture || !zoom.frame) return;
      if (event.cancelable) event.preventDefault();
      const g = gesture;
      const touches = event.targetTouches;
      if (touches.length !== g.count) return;
      const p = center(touches);
      const dx = p.x - g.last.x,
        dy = p.y - g.last.y;
      const travel = Math.hypot(dx, dy);
      if (g.count === 2) {
        const distance = span(touches);
        if (g.kind === 'pair') {
          const totalSpread = Math.abs(distance - g.startSpan);
          const totalTravel = Math.hypot(p.x - g.start.x, p.y - g.start.y);
          if (Math.max(totalSpread, totalTravel) < 12) return;
          // Lock once using cumulative motion: spread zooms, parallel motion scrolls.
          g.kind = totalSpread >= totalTravel * 0.7 && totalSpread >= 10 ? 'pinch' : 'scroll';
        }
        if (g.kind === 'pinch') {
          if (g.span > 0) zoom.zoomAt((zoom.scale * distance) / g.span, g.last, p);
          if (!g.direct) {
            clampCursorToViewport();
          }
        } else if (g.target) {
          send({ type: 'wheel', ...state.pos, dx: -dx, dy: -dy, modifiers: modifiers() });
        }
        g.span = distance;
      } else {
        if (!g.moved && travel < 3) return;
        clearTimeout(holdTimer);
        if (g.kind === 'pan') {
          zoom.panBy(dx, dy);
        } else {
          if (g.direct) {
            if (!g.drag) pointer('down', 0, modifiers());
            g.drag = true;
            state.pos = pointAt(p.x, p.y, true);
          } else {
            moveTrackpad(dx, dy);
          }
          pointer('move', 0, modifiers());
        }
      }
      g.moved = true;
      g.last = p;
    },
    { passive: false },
  );

  stage.addEventListener(
    'touchend',
    (event) => {
      if (!gesture) return;
      if (event.cancelable) event.preventDefault();
      clearTimeout(holdTimer);
      if (event.targetTouches.length) return;
      if (gesture.drag) endDrag();
      else if (gesture.kind === 'pinch' || gesture.kind === 'pan') {
        if (!gesture.direct) {
          clampCursorToViewport();
          pointer('move', 0, modifiers());
        }
      } else if (
        !gesture.moved &&
        (gesture.count === 1 || gesture.target)
      ) {
        const button = gesture.count === 2 ? 2 : 0;
        pulseCursorClick();
        pointer('down', button, modifiers());
        pointer('up', button, modifiers());
      }
      gesture = null;
    },
    { passive: false },
  );

  stage.addEventListener('touchcancel', () => {
    endDrag();
    gesture = null;
  });

  // TailscaleConnect : lecture du clavier tactile par différences (tsconnect-clavier.js), au lieu d'un envoi mot par mot.
  function combinaison(value) {
    if (!latched.size) return false;
    if (!/^[a-z\d]$/i.test(value)) {
      clearLatched?.();
      return false;
    }
    const code = /[a-z]/i.test(value) ? 'Key' + value.toUpperCase() : 'Digit' + value;
    const mods = modifiers();
    if (onBeforePaste && code === 'KeyV' && (((mods & 8) && !(mods & 1)) || (mods & 2)) && !(mods & 4)) {
      const consumed = consumeLatched ? consumeLatched() : [];
      const emit = emitKey || ((action, kcode, flags) => transmit({ type: 'key', action, code: kcode, modifiers: flags, repeat: false }));
      paste(
        () => {
          emit('down', code, mods);
          emit('up', code, mods);
          if (consumed.length) releaseLatchedCodes?.(consumed, emit);
        },
        undefined,
        () => {
          if (consumed.length) releaseLatchedCodes?.(consumed, emit);
        },
      );
      return true;
    }
    if (onRemoteClipboardAction && (code === 'KeyC' || code === 'KeyX') && (((mods & 8) && !(mods & 1)) || (mods & 2)) && !(mods & 4)) {
      enqueue(() => onRemoteClipboardAction());
    }
    // « KeyA » est une place sur un clavier américain : sur un PC en AZERTY, Ctrl+A devenait Ctrl+Q, et Ctrl+Z Ctrl+W.
    // L'hôte Linux cherche lui-même la touche qui porte cette lettre.
    if (getHost?.()?.platform === 'linux' && code.startsWith('Key')) {
      send({ type: 'lettre', text: value.toLowerCase() });
      clearLatched?.();
    } else {
      keyTap(code);
    }
    return true;
  }
  const clavier = installerClavier({
    champ: softKeyboard,
    envoyerTexte: (text) => send({ type: 'text', text }),
    appuyer: keyTap,
    combinaison,
  });
  function cancelSoftKeyboard() {
    if (softKeyboard) clavier.oublier();
  }
  document.addEventListener?.('touchstart', (event) => {
    if (event.target !== softKeyboard) clavier.oublier();
  }, { capture: true, passive: true });
  softKeyboard.addEventListener('blur', cancelSoftKeyboard);

  return {
    renderCursor,
    updateHudAvoidance,
    clearHudAvoidance: () => statsHud?.classList.remove('cursor-near'),
    moveTrackpad,
    cancelGesture() {
      clearTimeout(holdTimer);
      gesture = null;
    },
    cancelSoftKeyboard,
    isTouchGestureActive: () => Boolean(gesture),
    openSoftKeyboard() {
      clavier.ouvrir();
      softKeyboard.focus({ preventScroll: true });
    },
    closeSoftKeyboard() {
      if (document.activeElement === softKeyboard) stage.focus({ preventScroll: true });
    },
    isSoftKeyboardOpen: () => document.activeElement === softKeyboard,
  };
}
