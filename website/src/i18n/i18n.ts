import { TRANSLATIONS, type Locale, type TranslationPack } from './translations';

const STORAGE_KEY = 'sns-user-locale-choice';

function detectInitialLocale(): Locale {
  try {
    const saved = window.localStorage.getItem(STORAGE_KEY);
    if (saved === 'en' || saved === 'vi') return saved;
  } catch {
    // ignore storage errors
  }
  const pageLocale = document.documentElement.dataset.pageLocale;
  if (pageLocale === 'vi' || pageLocale === 'en') {
    return pageLocale;
  }
  const navLang = (navigator.language || '').toLowerCase();
  return navLang.startsWith('vi') ? 'vi' : 'en';
}

let currentLocale: Locale = detectInitialLocale();
const listeners = new Set<(locale: Locale, pack: TranslationPack) => void>();

export function getLocale(): Locale {
  return currentLocale;
}

export function getPack(): TranslationPack {
  return TRANSLATIONS[currentLocale];
}

export function onLocaleChange(fn: (locale: Locale, pack: TranslationPack) => void): () => void {
  listeners.add(fn);
  return () => listeners.delete(fn);
}

export function setLocale(next: Locale): void {
  if (next === currentLocale && document.documentElement.lang === TRANSLATIONS[next].htmlLang) {
    return;
  }
  currentLocale = next;
  try {
    window.localStorage.setItem(STORAGE_KEY, next);
  } catch {
    // ignore storage errors
  }
  applyStaticTranslations(TRANSLATIONS[next]);
  for (const fn of listeners) {
    fn(next, TRANSLATIONS[next]);
  }
}

function resolveKey(pack: TranslationPack, path: string): string | undefined {
  const parts = path.split('.');
  let cur: unknown = pack;
  for (const p of parts) {
    if (cur && typeof cur === 'object' && p in (cur as Record<string, unknown>)) {
      cur = (cur as Record<string, unknown>)[p];
    } else {
      return undefined;
    }
  }
  return typeof cur === 'string' ? cur : undefined;
}

export function applyStaticTranslations(pack: TranslationPack = getPack()): void {
  document.documentElement.lang = pack.htmlLang;
  document.title = pack.docTitle;
  const metaDesc = document.querySelector<HTMLMetaElement>('meta[name="description"]');
  if (metaDesc) metaDesc.content = pack.docDescription;

  for (const el of document.querySelectorAll<HTMLElement>('[data-i18n]')) {
    const key = el.dataset.i18n;
    if (!key) continue;
    const val = resolveKey(pack, key);
    if (val !== undefined) el.textContent = val;
  }

  for (const el of document.querySelectorAll<HTMLElement>('[data-i18n-aria]')) {
    const key = el.dataset.i18nAria;
    if (!key) continue;
    const val = resolveKey(pack, key);
    if (val !== undefined) el.setAttribute('aria-label', val);
  }

  for (const el of document.querySelectorAll<HTMLImageElement>('[data-i18n-src]')) {
    const key = el.dataset.i18nSrc;
    if (!key) continue;
    const val = resolveKey(pack, key);
    if (val !== undefined && el.getAttribute('src') !== val) {
      el.setAttribute('src', val);
    }
  }

  for (const el of document.querySelectorAll<HTMLImageElement>('[data-i18n-alt]')) {
    const key = el.dataset.i18nAlt;
    if (!key) continue;
    const val = resolveKey(pack, key);
    if (val !== undefined) el.setAttribute('alt', val);
  }

  for (const btn of document.querySelectorAll<HTMLButtonElement>('[data-lang-btn]')) {
    const active = btn.dataset.langBtn === currentLocale;
    btn.setAttribute('aria-pressed', active ? 'true' : 'false');
    btn.classList.toggle('is-active', active);
  }
}
