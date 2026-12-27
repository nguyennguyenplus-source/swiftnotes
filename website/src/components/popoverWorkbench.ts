import gsap from 'gsap';
import { getPack, onLocaleChange } from '../i18n/i18n';

const TAB_ICONS: Record<string, string> = {
  'pen-rgba':
    '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.65" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M17 3a2.8 2.8 0 1 1 4 4L7.5 20.5 2 22l1.5-5.5Z"/></svg>',
  'shapes-3d':
    '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.65" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M21 8a2 2 0 0 0-1-1.73l-7-4a2 2 0 0 0-2 0l-7 4A2 2 0 0 0 3 8v8a2 2 0 0 0 1 1.73l7 4a2 2 0 0 0 2 0l7-4A2 2 0 0 0 21 16Z"/><path d="m3.3 7 8.7 5 8.7-5"/><path d="M12 22V12"/></svg>',
  gamma:
    '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.65" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M3 19c4-1 7-4 9-9s5-6 9-6"/><path d="M3 3v18h18"/></svg>',
  paper:
    '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.65" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><rect x="3" y="3" width="18" height="18" rx="2"/><path d="M3 9h18M3 15h18M9 3v18M15 3v18"/></svg>',
  eraser:
    '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.65" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="m7 21-4.3-4.3c-1-1-1-2.5 0-3.4l9.6-9.6c1-1 2.5-1 3.4 0l5.6 5.6c1 1 1 2.5 0 3.4L13 21"/><path d="M22 21H7"/></svg>',
  'vault-e2ee':
    '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.65" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><rect x="3" y="11" width="18" height="11" rx="2"/><path d="M7 11V7a5 5 0 0 1 10 0v4"/></svg>',
};

export function initPopoverWorkbench(): () => void {
  const tabsRoot = document.getElementById('wb-tabs');
  const stage = document.getElementById('wb-stage');
  const stageImg = document.getElementById('wb-shot') as HTMLImageElement | null;
  const copyTag = document.getElementById('wb-tag');
  const copyTitle = document.getElementById('wb-title');
  const copyDesc = document.getElementById('wb-desc');
  const copyBullets = document.getElementById('wb-bullets');
  if (!tabsRoot || !stageImg || !copyTitle || !copyDesc || !copyBullets) {
    return () => {};
  }

  let activeIdx = 0;

  // Smooth tactile 3D tilt on desktop popover specimen stage
  let rotXTo: gsap.QuickToFunc | null = null;
  let rotYTo: gsap.QuickToFunc | null = null;
  const reduced = () => window.matchMedia('(prefers-reduced-motion: reduce)').matches;
  const canTilt = () => window.matchMedia('(min-width: 960px) and (pointer: fine)').matches && !reduced();

  if (stage) {
    gsap.set(stageImg, { transformPerspective: 1000 });
    rotXTo = gsap.quickTo(stageImg, 'rotationX', { duration: 0.35, ease: 'power3.out' });
    rotYTo = gsap.quickTo(stageImg, 'rotationY', { duration: 0.35, ease: 'power3.out' });
  }

  const onStageMove = (e: PointerEvent) => {
    if (!stage || !rotXTo || !rotYTo || !canTilt()) return;
    const rect = stage.getBoundingClientRect();
    const nx = (e.clientX - rect.left) / Math.max(1, rect.width) - 0.5;
    const ny = (e.clientY - rect.top) / Math.max(1, rect.height) - 0.5;
    rotYTo(nx * 8.5);
    rotXTo(-ny * 8.5);
  };

  const onStageLeave = () => {
    if (!rotXTo || !rotYTo) return;
    rotXTo(0);
    rotYTo(0);
  };

  stage?.addEventListener('pointermove', onStageMove);
  stage?.addEventListener('pointerleave', onStageLeave);

  const renderTabs = () => {
    const { items } = getPack().tools;
    tabsRoot.innerHTML = '';
    items.forEach((item, idx) => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = `wb-tab${idx === activeIdx ? ' is-active' : ''}`;
      btn.setAttribute('role', 'tab');
      btn.setAttribute('aria-selected', idx === activeIdx ? 'true' : 'false');
      btn.innerHTML = `<span class="wb-tab-label">${TAB_ICONS[item.id] ?? ''}<span>${item.tabLabel}</span></span><img class="wb-tab-thumb" src="${item.image}" alt="" loading="lazy" aria-hidden="true" />`;
      btn.addEventListener('click', () => selectTab(idx, true));
      btn.addEventListener('keydown', (e) => {
        if (e.key === 'ArrowDown') {
          e.preventDefault();
          const next = (idx + 1) % items.length;
          selectTab(next, true);
          (tabsRoot.children[next] as HTMLButtonElement | undefined)?.focus();
        } else if (e.key === 'ArrowUp') {
          e.preventDefault();
          const prev = (idx - 1 + items.length) % items.length;
          selectTab(prev, true);
          (tabsRoot.children[prev] as HTMLButtonElement | undefined)?.focus();
        }
      });
      tabsRoot.appendChild(btn);
    });
  };

  const renderContent = (animate: boolean) => {
    const { items } = getPack().tools;
    const item = items[activeIdx] ?? items[0];
    if (!item) return;

    const apply = () => {
      stageImg.src = item.image;
      stageImg.alt = item.alt;
      if (copyTag) copyTag.textContent = item.benefitTag;
      copyTitle.textContent = item.title;
      copyDesc.textContent = item.description;
      copyBullets.innerHTML = item.bullets.map((b) => `<li>${b}</li>`).join('');
    };

    if (!animate || reduced()) {
      apply();
      return;
    }

    gsap.killTweensOf([stageImg, copyTitle, copyDesc, copyBullets]);
    apply();
    gsap.fromTo(
      stageImg,
      { autoAlpha: 0.2, y: 14, scale: 0.96, rotationX: 0, rotationY: 0 },
      { autoAlpha: 1, y: 0, scale: 1, duration: 0.4, ease: 'expo.out' }
    );
    gsap.fromTo(
      [copyTitle, copyDesc, copyBullets],
      { autoAlpha: 0.35, y: 8 },
      { autoAlpha: 1, y: 0, duration: 0.3, stagger: 0.04, ease: 'power2.out' }
    );
  };

  const selectTab = (idx: number, animate: boolean) => {
    activeIdx = idx;
    tabsRoot.querySelectorAll<HTMLButtonElement>('.wb-tab').forEach((btn, i) => {
      const on = i === idx;
      btn.classList.toggle('is-active', on);
      btn.setAttribute('aria-selected', on ? 'true' : 'false');
    });
    renderContent(animate);
  };

  const preload = () => {
    for (const item of getPack().tools.items) {
      const im = new Image();
      im.src = item.image;
    }
  };
  if ('requestIdleCallback' in window) {
    (window as Window & { requestIdleCallback: (cb: () => void) => void }).requestIdleCallback(preload);
  } else {
    setTimeout(preload, 400);
  }

  renderTabs();
  renderContent(false);
  const offLocale = onLocaleChange(() => {
    renderTabs();
    renderContent(false);
  });

  return () => {
    stage?.removeEventListener('pointermove', onStageMove);
    stage?.removeEventListener('pointerleave', onStageLeave);
    offLocale();
  };
}
