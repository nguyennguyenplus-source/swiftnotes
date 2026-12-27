import '@fontsource/be-vietnam-pro/400.css';
import '@fontsource/be-vietnam-pro/500.css';
import '@fontsource/be-vietnam-pro/600.css';
import '@fontsource/be-vietnam-pro/700.css';
import '@fontsource/jetbrains-mono/400.css';
import '@fontsource/jetbrains-mono/500.css';
import '@fontsource/jetbrains-mono/600.css';

const STORAGE_KEY = 'sns-user-locale-choice';
const RELEASES_API = 'https://api.github.com/repos/nguyennguyenplus-source/swiftnotes/releases/latest';

function applySubLang(lang: 'vi' | 'en'): void {
  document.documentElement.lang = lang;
  document.documentElement.dataset.activeSubLang = lang;
  document.querySelectorAll<HTMLButtonElement>('[data-lang-btn]').forEach((btn) => {
    const active = btn.dataset.langBtn === lang;
    btn.classList.toggle('is-active', active);
    btn.setAttribute('aria-pressed', active ? 'true' : 'false');
  });
}

function bootSubpage(): void {
  let initial: 'vi' | 'en' = 'vi';
  try {
    const saved = window.localStorage.getItem(STORAGE_KEY);
    if (saved === 'en' || saved === 'vi') initial = saved;
    else if ((navigator.language || '').toLowerCase().startsWith('en')) initial = 'en';
  } catch {
    // keep default
  }
  applySubLang(initial);

  document.querySelectorAll<HTMLButtonElement>('[data-lang-btn]').forEach((btn) => {
    btn.addEventListener('click', () => {
      const lang = btn.dataset.langBtn;
      if (lang === 'vi' || lang === 'en') {
        try {
          window.localStorage.setItem(STORAGE_KEY, lang);
        } catch {
          // ignore
        }
        applySubLang(lang);
      }
    });
  });

  // Hydrate direct win64-setup.exe download link from GitHub Releases API
  fetch(RELEASES_API, { headers: { Accept: 'application/vnd.github+json' } })
    .then((r) => (r.ok ? r.json() : null))
    .then((data: { assets?: Array<{ name: string; browser_download_url: string }> } | null) => {
      const exe = data?.assets?.find((a) => a.name.endsWith('win64-setup.exe'));
      if (exe) {
        document.querySelectorAll<HTMLAnchorElement>('[data-win-dl]').forEach((a) => {
          a.href = exe.browser_download_url;
        });
      }
    })
    .catch(() => {
      // keep fallback /releases/latest
    });
}

if (document.readyState === 'loading') {
  document.addEventListener('DOMContentLoaded', bootSubpage, { once: true });
} else {
  bootSubpage();
}
