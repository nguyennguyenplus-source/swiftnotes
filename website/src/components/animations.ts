import gsap from 'gsap';
import { ScrollTrigger } from 'gsap/ScrollTrigger';
import { getPack, onLocaleChange } from '../i18n/i18n';

gsap.registerPlugin(ScrollTrigger);

type ShortcutFilter = 'all' | 'ink' | 'study' | 'file';

export function initShortcuts(): () => void {
  const keyGrid = document.getElementById('shortcut-key-grid');
  const outKey = document.getElementById('shortcut-active-key');
  const outTitle = document.getElementById('shortcut-active-title');
  const outDesc = document.getElementById('shortcut-active-desc');
  const filterBtns = Array.from(document.querySelectorAll<HTMLButtonElement>('[data-sc-filter]'));
  if (!keyGrid || !outKey || !outTitle || !outDesc) return () => {};

  let activeFilter: ShortcutFilter = 'all';
  let activeKey = 'B';

  const getFiltered = () => {
    const all = getPack().precision.shortcuts;
    return activeFilter === 'all' ? all : all.filter((sc) => sc.category === activeFilter);
  };

  const updateReadout = () => {
    const list = getFiltered();
    const cur = list.find((sc) => sc.keys === activeKey) ?? list[0];
    if (!cur) return;
    activeKey = cur.keys;
    outKey.textContent = cur.keys;
    outTitle.textContent = cur.action;
    outDesc.textContent = cur.detail;
    keyGrid.querySelectorAll<HTMLButtonElement>('.keycap').forEach((btn) => {
      const on = btn.dataset.keyVal === activeKey;
      btn.classList.toggle('is-active', on);
      btn.setAttribute('aria-pressed', on ? 'true' : 'false');
    });
  };

  const renderButtons = () => {
    const list = getFiltered();
    keyGrid.innerHTML = '';
    list.forEach((sc) => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = `keycap${sc.keys === activeKey ? ' is-active' : ''}`;
      btn.dataset.keyVal = sc.keys;
      btn.textContent = sc.keys;
      btn.setAttribute('aria-pressed', sc.keys === activeKey ? 'true' : 'false');
      btn.addEventListener('click', () => {
        activeKey = sc.keys;
        updateReadout();
      });
      keyGrid.appendChild(btn);
    });
    updateReadout();
  };

  const onKeyDown = (e: KeyboardEvent) => {
    const t = e.target as HTMLElement | null;
    if (t && (t.tagName === 'INPUT' || t.tagName === 'TEXTAREA' || t.isContentEditable)) return;
    if (e.key === 'Tab' || e.key === 'F6') return;
    const upper = e.key.toUpperCase();
    const all = getPack().precision.shortcuts;
    const match = all.find((sc) => {
      if (e.ctrlKey && e.shiftKey && sc.keys.toLowerCase() === `ctrl+shift+${e.key.toLowerCase()}`) return true;
      if (e.ctrlKey && !e.shiftKey && sc.keys.toLowerCase() === `ctrl+${e.key.toLowerCase()}`) return true;
      if (!e.ctrlKey && !e.metaKey && !e.altKey && sc.keys.toUpperCase() === upper) return true;
      return false;
    });
    if (match) {
      activeKey = match.keys;
      if (activeFilter !== 'all' && match.category !== activeFilter) {
        activeFilter = 'all';
        filterBtns.forEach((b) => {
          const on = b.dataset.scFilter === 'all';
          b.classList.toggle('is-active', on);
          b.setAttribute('aria-pressed', on ? 'true' : 'false');
        });
        renderButtons();
      } else {
        updateReadout();
      }
    }
  };

  filterBtns.forEach((btn) => {
    btn.addEventListener('click', () => {
      const f = (btn.dataset.scFilter || 'all') as ShortcutFilter;
      activeFilter = f;
      filterBtns.forEach((b) => {
        const on = b === btn;
        b.classList.toggle('is-active', on);
        b.setAttribute('aria-pressed', on ? 'true' : 'false');
      });
      renderButtons();
    });
  });

  window.addEventListener('keydown', onKeyDown);
  const offLocale = onLocaleChange(renderButtons);
  renderButtons();

  return () => {
    window.removeEventListener('keydown', onKeyDown);
    offLocale();
  };
}

export function initAnimations(): () => void {
  const mm = gsap.matchMedia();

  // Subtle cursor-reactive drafting grid spotlight in Hero (throttled via rAF)
  const hero = document.querySelector<HTMLElement>('.hero');
  let gridRaf = 0;
  let lastMx = 50;
  let lastMy = 35;
  const onHeroMove = (e: PointerEvent) => {
    if (!hero) return;
    const rect = hero.getBoundingClientRect();
    lastMx = ((e.clientX - rect.left) / Math.max(1, rect.width)) * 100;
    lastMy = ((e.clientY - rect.top) / Math.max(1, rect.height)) * 100;
    if (!gridRaf) {
      gridRaf = requestAnimationFrame(() => {
        gridRaf = 0;
        hero.style.setProperty('--mx', `${lastMx.toFixed(1)}%`);
        hero.style.setProperty('--my', `${lastMy.toFixed(1)}%`);
      });
    }
  };
  hero?.addEventListener('pointermove', onHeroMove);

  mm.add(
    {
      isDesktop: '(min-width: 960px)',
      reduceMotion: '(prefers-reduced-motion: reduce)',
    },
    (context) => {
      const { isDesktop, reduceMotion } = context.conditions ?? {};
      if (reduceMotion) return;

      // 0. Top scroll progress hairline
      const progressBar = document.getElementById('scroll-progress');
      if (progressBar) {
        gsap.fromTo(
          progressBar,
          { scaleX: 0 },
          {
            scaleX: 1,
            ease: 'none',
            scrollTrigger: {
              trigger: document.documentElement,
              start: 'top top',
              end: 'bottom bottom',
              scrub: 0.25,
            },
          }
        );
      }

      // 1. Subtle above-the-fold hero settle (content stays visible immediately!)
      gsap.from('.hero-title span', {
        y: 26,
        autoAlpha: 0.25,
        duration: 0.78,
        stagger: 0.09,
        ease: 'expo.out',
        clearProps: 'transform,opacity,visibility',
      });

      gsap.from('.hero-audience-row span', {
        y: 12,
        autoAlpha: 0.3,
        duration: 0.55,
        stagger: 0.06,
        delay: 0.14,
        ease: 'power3.out',
        clearProps: 'transform,opacity,visibility',
      });

      // 2. Hero 3D app stage scrub (levels smoothly from tilted drafting-desk angle)
      const stage3d = document.querySelector<HTMLElement>('.curtain-stage-3d');
      if (isDesktop && stage3d) {
        gsap.fromTo(
          stage3d,
          { rotateX: 6.5, scale: 0.968, transformPerspective: 1400, transformOrigin: 'center bottom' },
          {
            rotateX: 0,
            scale: 1,
            ease: 'none',
            scrollTrigger: {
              trigger: '.curtain-shell',
              start: 'top 92%',
              end: 'center 42%',
              scrub: 0.55,
            },
          }
        );
      }

      // 3. Self-drawing real handwritten SVG ink accents across sections
      const drawPaths = gsap.utils.toArray<SVGPathElement>('[data-ink-draw]');
      drawPaths.forEach((path) => {
        const len = Math.ceil(path.getTotalLength());
        gsap.set(path, { strokeDasharray: len, strokeDashoffset: len });
        gsap.to(path, {
          strokeDashoffset: 0,
          duration: 1.05,
          ease: 'power2.inOut',
          scrollTrigger: {
            trigger: path.closest('svg') ?? path,
            start: 'top 86%',
            once: true,
          },
        });
      });

      // 4. Persona cards staggered lift reveal
      const personaCards = gsap.utils.toArray<HTMLElement>('.persona-card');
      if (personaCards.length > 0) {
        gsap.from(personaCards, {
          y: 28,
          autoAlpha: 0.25,
          duration: 0.68,
          stagger: 0.11,
          ease: 'expo.out',
          clearProps: 'transform,opacity,visibility',
          scrollTrigger: {
            trigger: '#persona-grid',
            start: 'top 84%',
            once: true,
          },
        });
      }

      // 5. Speed & Battery pillars subtle depth scrub (desktop)
      const speedPillars = gsap.utils.toArray<HTMLElement>('.speed-pillar');
      if (isDesktop && speedPillars.length === 3) {
        const tl = gsap.timeline({
          scrollTrigger: {
            trigger: '#architecture',
            start: 'top 82%',
            end: 'center 48%',
            scrub: 0.6,
          },
        });
        tl.from(speedPillars[0], { x: -18, autoAlpha: 0.65, ease: 'none' }, 0)
          .from(speedPillars[1], { scale: 0.97, autoAlpha: 0.72, ease: 'none' }, 0)
          .from(speedPillars[2], { x: 18, autoAlpha: 0.65, ease: 'none' }, 0);
      }

      // 6. Everyday comparison bars scaleX on scroll enter
      const fills = gsap.utils.toArray<HTMLElement>('.metric-fill');
      if (fills.length > 0) {
        gsap.from(fills, {
          scaleX: 0,
          duration: 0.8,
          stagger: 0.06,
          ease: 'expo.out',
          scrollTrigger: {
            trigger: '#compare-metrics',
            start: 'top 86%',
            once: true,
          },
        });
      }

      // 7. Batched section reveals using compositor transforms only
      const reveals = gsap.utils.toArray<HTMLElement>('.precision-figure, .archive-list, .verify-box, .pkg-card');
      if (reveals.length > 0) {
        ScrollTrigger.batch(reveals, {
          start: 'top 88%',
          once: true,
          onEnter: (batch) => {
            gsap.from(batch, {
              y: 22,
              autoAlpha: 0.35,
              duration: 0.62,
              stagger: 0.07,
              ease: 'power3.out',
              clearProps: 'transform,opacity,visibility',
            });
          },
        });
      }
    }
  );

  const offLocale = onLocaleChange(() => {
    requestAnimationFrame(() => ScrollTrigger.refresh());
  });

  return () => {
    hero?.removeEventListener('pointermove', onHeroMove);
    if (gridRaf) cancelAnimationFrame(gridRaf);
    offLocale();
    mm.revert();
  };
}
