import '@fontsource/be-vietnam-pro/400.css';
import '@fontsource/be-vietnam-pro/500.css';
import '@fontsource/be-vietnam-pro/600.css';
import '@fontsource/be-vietnam-pro/700.css';
import '@fontsource/jetbrains-mono/400.css';
import '@fontsource/jetbrains-mono/500.css';
import '@fontsource/jetbrains-mono/600.css';

import { initAnimations, initShortcuts } from './components/animations';
import { initHeroCurtain } from './components/heroCurtain';
import { initInkBench } from './components/inkBench';
import { initPopoverWorkbench } from './components/popoverWorkbench';
import { initReleases } from './components/releases';
import { initStoryStage } from './components/storyStage';
import { initVectorLoupe } from './components/vectorLoupe';
import { applyStaticTranslations, setLocale } from './i18n/i18n';

function initMobileMenu(): () => void {
  const toggle = document.getElementById('nav-toggle') as HTMLButtonElement | null;
  const drawer = document.getElementById('mobile-drawer');
  if (!toggle || !drawer) return () => {};

  const setOpen = (open: boolean) => {
    drawer.classList.toggle('is-open', open);
    toggle.setAttribute('aria-expanded', open ? 'true' : 'false');
  };

  const onToggle = () => setOpen(!drawer.classList.contains('is-open'));
  const onLinkClick = () => setOpen(false);
  const onKey = (e: KeyboardEvent) => {
    if (e.key === 'Escape') setOpen(false);
  };

  toggle.addEventListener('click', onToggle);
  drawer.querySelectorAll('a').forEach((a) => a.addEventListener('click', onLinkClick));
  window.addEventListener('keydown', onKey);

  return () => {
    toggle.removeEventListener('click', onToggle);
    drawer.querySelectorAll('a').forEach((a) => a.removeEventListener('click', onLinkClick));
    window.removeEventListener('keydown', onKey);
  };
}

function initLanguageButtons(): void {
  document.querySelectorAll<HTMLButtonElement>('[data-lang-btn]').forEach((btn) => {
    btn.addEventListener('click', () => {
      const lang = btn.dataset.langBtn;
      if (lang === 'en' || lang === 'vi') {
        setLocale(lang);
      }
    });
  });
}

function boot(): void {
  applyStaticTranslations();
  initLanguageButtons();
  initMobileMenu();
  initReleases();
  initHeroCurtain();
  initInkBench();
  initStoryStage();
  initPopoverWorkbench();
  initVectorLoupe();
  initShortcuts();
  initAnimations();
}

if (document.readyState === 'loading') {
  document.addEventListener('DOMContentLoaded', boot, { once: true });
} else {
  boot();
}
