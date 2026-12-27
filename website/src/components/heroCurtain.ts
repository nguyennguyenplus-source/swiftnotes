import gsap from 'gsap';
import { getPack, onLocaleChange } from '../i18n/i18n';

export function initHeroCurtain(): () => void {
  const frame = document.getElementById('hero-curtain-frame');
  const range = document.getElementById('hero-curtain-range') as HTMLInputElement | null;
  const toggleBtn = document.getElementById('hero-toggle-bb') as HTMLButtonElement | null;
  if (!frame || !range || !toggleBtn) return () => {};

  const state = { pct: 84 };
  let userTouched = false;
  const applySplit = (val: number) => {
    const clamped = Math.max(0, Math.min(100, val));
    frame.style.setProperty('--split', `${clamped.toFixed(2)}%`);
    range.value = String(Math.round(clamped));
    const darkDominant = clamped < 50;
    const pack = getPack();
    toggleBtn.textContent = darkDominant ? pack.hero.toggleLight : pack.hero.toggleBlackboard;
    toggleBtn.setAttribute('aria-pressed', darkDominant ? 'true' : 'false');
  };

  const quickSplit = gsap.quickTo(state, 'pct', {
    duration: 0.16,
    ease: 'power3.out',
    onUpdate: () => applySplit(state.pct),
  });

  const reducedMotion = window.matchMedia('(prefers-reduced-motion: reduce)');
  let dragging = false;

  const setFromClientX = (clientX: number, instant = false) => {
    userTouched = true;
    const rect = frame.getBoundingClientRect();
    const pct = ((clientX - rect.left) / Math.max(1, rect.width)) * 100;
    if (instant || reducedMotion.matches) {
      state.pct = Math.max(0, Math.min(100, pct));
      applySplit(state.pct);
    } else {
      quickSplit(Math.max(0, Math.min(100, pct)));
    }
  };

  const onInput = () => {
    userTouched = true;
    const val = Number(range.value);
    state.pct = val;
    applySplit(val);
  };

  const onPointerDown = (e: PointerEvent) => {
    dragging = true;
    setFromClientX(e.clientX, true);
  };
  const onPointerMove = (e: PointerEvent) => {
    if (!dragging) return;
    setFromClientX(e.clientX);
  };
  const onPointerUp = () => {
    dragging = false;
  };

  const toggleBlackboard = () => {
    userTouched = true;
    const target = state.pct < 50 ? 94 : 6;
    if (reducedMotion.matches) {
      state.pct = target;
      applySplit(target);
      return;
    }
    gsap.to(state, {
      pct: target,
      duration: 0.65,
      ease: 'expo.out',
      overwrite: true,
      onUpdate: () => applySplit(state.pct),
    });
  };

  const onKeyDown = (e: KeyboardEvent) => {
    const targetEl = e.target as HTMLElement | null;
    if (
      targetEl &&
      (targetEl.tagName === 'INPUT' || targetEl.tagName === 'TEXTAREA' || targetEl.isContentEditable)
    ) {
      return;
    }
    if (e.key === 'b' || e.key === 'B') {
      if (!e.ctrlKey && !e.metaKey && !e.altKey) {
        const rect = frame.getBoundingClientRect();
        if (rect.top < window.innerHeight && rect.bottom > 0) {
          toggleBlackboard();
        }
      }
    }
  };

  range.addEventListener('input', onInput);
  range.addEventListener('pointerdown', onPointerDown);
  window.addEventListener('pointermove', onPointerMove);
  window.addEventListener('pointerup', onPointerUp);
  toggleBtn.addEventListener('click', toggleBlackboard);
  window.addEventListener('keydown', onKeyDown);

  const offLocale = onLocaleChange(() => applySplit(state.pct));
  applySplit(reducedMotion.matches ? 56 : state.pct);

  if (!reducedMotion.matches) {
    gsap.to(state, {
      pct: 56,
      duration: 1.15,
      delay: 0.25,
      ease: 'expo.out',
      onUpdate: () => {
        if (!userTouched) applySplit(state.pct);
      },
    });
  }

  return () => {
    range.removeEventListener('input', onInput);
    range.removeEventListener('pointerdown', onPointerDown);
    window.removeEventListener('pointermove', onPointerMove);
    window.removeEventListener('pointerup', onPointerUp);
    toggleBtn.removeEventListener('click', toggleBlackboard);
    window.removeEventListener('keydown', onKeyDown);
    offLocale();
  };
}
