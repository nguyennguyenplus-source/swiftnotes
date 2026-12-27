import gsap from 'gsap';
import { ScrollTrigger } from 'gsap/ScrollTrigger';
import { getPack, onLocaleChange } from '../i18n/i18n';

gsap.registerPlugin(ScrollTrigger);

export function initStoryStage(): () => void {
  const pinWrap = document.getElementById('story-pin-wrap');
  const stage = document.getElementById('story-visual');
  const cards = Array.from(document.querySelectorAll<HTMLButtonElement>('[data-story-step]'));
  const progressFill = document.getElementById('story-progress-fill');
  const layers = Array.from(document.querySelectorAll<HTMLElement>('.story-layer'));
  const splitImg = document.getElementById('story-split-img') as HTMLImageElement | null;
  const insetCard = document.getElementById('story-inset-card');
  const laserDot = document.getElementById('story-laser-dot');

  if (!pinWrap || !stage || cards.length === 0 || layers.length < 3) return () => {};

  let activeIdx = 0;
  let desktopTrigger: ScrollTrigger | null = null;

  const setActiveChapter = (idx: number) => {
    const clamped = Math.max(0, Math.min(2, idx));
    if (clamped === activeIdx && cards[clamped]?.classList.contains('is-active')) return;
    activeIdx = clamped;
    cards.forEach((btn, i) => {
      const on = i === clamped;
      btn.classList.toggle('is-active', on);
      btn.setAttribute('aria-pressed', on ? 'true' : 'false');
    });
    stage.dataset.activeAct = String(clamped);
  };

  const applyStaticState = (idx: number) => {
    setActiveChapter(idx);
    gsap.set(layers[0], { autoAlpha: idx === 0 ? 1 : 0, scale: 1 });
    gsap.set(layers[1], { autoAlpha: idx === 1 ? 1 : 0, scale: 1 });
    gsap.set(layers[2], { autoAlpha: idx === 2 ? 1 : 0, clipPath: 'inset(0% 0% 0% 0%)' });
    if (insetCard) gsap.set(insetCard, { autoAlpha: idx === 2 ? 1 : 0, y: 0 });
    if (progressFill) gsap.set(progressFill, { scaleY: (idx + 1) / 3 });
  };

  const syncLocalizedMedia = () => {
    const pack = getPack().story;
    cards.forEach((btn, i) => {
      const act = pack.acts[i];
      if (!act) return;
      const t = btn.querySelector('.story-step-time');
      const h = btn.querySelector('h3');
      const p = btn.querySelector('p');
      if (t) t.textContent = act.timeLabel;
      if (h) h.textContent = act.title;
      if (p) p.textContent = act.desc;
    });
    if (splitImg) {
      splitImg.src = getPack().htmlLang === 'vi'
        ? './assets/screenshots/splitview-quantum-vi.png'
        : './assets/screenshots/splitview-quantum-en.png';
    }
  };

  const mm = gsap.matchMedia();

  mm.add(
    {
      isDesktop: '(min-width: 960px)',
      reduceMotion: '(prefers-reduced-motion: reduce)',
    },
    (context) => {
      const { isDesktop, reduceMotion } = context.conditions ?? {};
      desktopTrigger = null;

      if (!isDesktop || reduceMotion) {
        applyStaticState(activeIdx);
        return;
      }

      // Reset layers cleanly for pinned scroll choreography
      gsap.set(layers[0], { autoAlpha: 1, scale: 1 });
      gsap.set(layers[1], { autoAlpha: 0, scale: 1.03 });
      gsap.set(layers[2], { autoAlpha: 1, clipPath: 'inset(0% 0% 0% 100%)' });
      if (insetCard) gsap.set(insetCard, { autoAlpha: 0, y: 28, scale: 0.96 });
      if (progressFill) gsap.set(progressFill, { scaleY: 0.08 });
      if (laserDot) gsap.set(laserDot, { x: 0, y: 0, autoAlpha: 0 });

      const tl = gsap.timeline({
        defaults: { ease: 'none' },
        scrollTrigger: {
          trigger: pinWrap,
          start: 'top top+=72',
          end: '+=210%',
          pin: true,
          scrub: 0.55,
          invalidateOnRefresh: true,
          onUpdate: (self) => {
            const p = self.progress;
            if (p < 0.36) setActiveChapter(0);
            else if (p < 0.7) setActiveChapter(1);
            else setActiveChapter(2);
          },
        },
      });
      desktopTrigger = tl.scrollTrigger ?? null;

      // Progress indicator tracks entire journey
      if (progressFill) {
        tl.to(progressFill, { scaleY: 1, duration: 1 }, 0);
      }

      // Act 1 -> Act 2 (0.28 .. 0.48)
      tl.to(layers[0], { autoAlpha: 0, scale: 0.97, duration: 0.2 }, 0.28)
        .to(layers[1], { autoAlpha: 1, scale: 1, duration: 0.22 }, 0.28);

      // Act 2 -> Act 3 Blackboard wipe reveal (0.60 .. 0.84)
      tl.to(layers[2], { clipPath: 'inset(0% 0% 0% 0%)', duration: 0.24 }, 0.6);

      if (insetCard) {
        tl.to(insetCard, { autoAlpha: 1, y: 0, scale: 1, duration: 0.18 }, 0.72);
      }

      if (laserDot) {
        tl.to(laserDot, { autoAlpha: 1, duration: 0.06 }, 0.74)
          .to(laserDot, { x: 118, y: -26, duration: 0.1 }, 0.76)
          .to(laserDot, { x: 204, y: 12, duration: 0.1 }, 0.86);
      }
    }
  );

  // Clicking a chapter card jumps straight to that act
  const clickHandlers: Array<{ el: HTMLButtonElement; fn: () => void }> = [];
  cards.forEach((btn, idx) => {
    const fn = () => {
      if (desktopTrigger) {
        const targets = [0.05, 0.5, 0.94];
        const y = desktopTrigger.start + (desktopTrigger.end - desktopTrigger.start) * targets[idx];
        window.scrollTo({ top: y, behavior: 'smooth' });
      } else {
        applyStaticState(idx);
      }
    };
    btn.addEventListener('click', fn);
    clickHandlers.push({ el: btn, fn });
  });

  const offLocale = onLocaleChange(() => {
    syncLocalizedMedia();
    requestAnimationFrame(() => ScrollTrigger.refresh());
  });

  syncLocalizedMedia();
  setActiveChapter(0);

  return () => {
    offLocale();
    clickHandlers.forEach(({ el, fn }) => el.removeEventListener('click', fn));
    mm.revert();
  };
}
