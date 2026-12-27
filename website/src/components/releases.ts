import { getPack, onLocaleChange } from '../i18n/i18n';

interface GithubAsset {
  name: string;
  browser_download_url: string;
  size: number;
}

interface GithubRelease {
  tag_name: string;
  html_url: string;
  assets: GithubAsset[];
}

const DEFAULT_TAG = 'v0.9.11';
const RELEASES_API = 'https://api.github.com/repos/nguyennguyenplus-source/swiftnotes/releases/latest';
const RELEASES_LATEST_PAGE = 'https://github.com/nguyennguyenplus-source/swiftnotes/releases/latest';

const PERSONA_ICONS: Record<string, string> = {
  student:
    '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M12 20h9"/><path d="M16.5 3.5a2.1 2.1 0 0 1 3 3L7 19l-4 1 1-4Z"/></svg>',
  researcher:
    '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M2 3h6a4 4 0 0 1 4 4v14a3 3 0 0 0-3-3H2z"/><path d="M22 3h-6a4 4 0 0 0-4 4v14a3 3 0 0 1 3-3h7z"/></svg>',
  teacher:
    '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><rect x="2" y="3" width="20" height="14" rx="2"/><line x1="8" y1="21" x2="16" y2="21"/><line x1="12" y1="17" x2="12" y2="21"/></svg>',
};

function formatMb(bytes: number): string {
  if (!Number.isFinite(bytes) || bytes <= 0) return '';
  return `${(bytes / (1024 * 1024)).toFixed(1)} MB`;
}

function detectOs(): 'linux' | 'windows' {
  const ua = (navigator.userAgent || '').toLowerCase();
  if (ua.includes('linux') && !ua.includes('android')) return 'linux';
  return 'windows';
}

export function initReleases(): () => void {
  const tagEl = document.getElementById('release-tag-val');
  const navVersion = document.getElementById('header-version');
  const heroPrimary = document.getElementById('hero-download-btn') as HTMLAnchorElement | null;
  const heroPortable = document.getElementById('hero-portable-link') as HTMLAnchorElement | null;
  const heroLinux = document.getElementById('hero-linux-link') as HTMLAnchorElement | null;
  const heroAudiences = document.getElementById('hero-audiences');
  const heroSpecs = document.getElementById('hero-specs');
  const personaGrid = document.getElementById('persona-grid');
  const pkgGrid = document.getElementById('pkg-grid');
  const verifyCmd = document.getElementById('verify-cmd');
  const copyBtn = document.getElementById('verify-copy-btn') as HTMLButtonElement | null;
  const changelogList = document.getElementById('changelog-list');
  const archiveList = document.getElementById('archive-list');
  const matrixBody = document.getElementById('format-matrix-body');
  const archLayers = document.getElementById('arch-layers');
  const compareLedger = document.getElementById('compare-metrics');
  const footprintBlocks = document.getElementById('footprint-blocks');
  const compareCards = document.getElementById('compare-cards');
  const faqList = document.getElementById('faq-list');

  let resolvedRelease: GithubRelease | null = null;
  const detectedOs = detectOs();

  const getSetupFilename = () => {
    const tag = resolvedRelease?.tag_name || DEFAULT_TAG;
    const match = resolvedRelease?.assets.find((a) => a.name.endsWith('win64-setup.exe'));
    return match ? match.name : `SwiftNoteS-${tag}-win64-setup.exe`;
  };

  const renderDynamicSections = () => {
    const pack = getPack();

    // Sync header version & SHA-256 verification command
    const tag = resolvedRelease?.tag_name || DEFAULT_TAG;
    if (navVersion) navVersion.textContent = tag;
    if (tagEl) tagEl.textContent = tag;
    if (verifyCmd) {
      verifyCmd.textContent = `Get-FileHash .\\${getSetupFilename()} -Algorithm SHA256`;
    }

    // Bind hero quick-download links
    const winSetup = resolvedRelease?.assets.find((a) => a.name.endsWith('win64-setup.exe'));
    const winZip = resolvedRelease?.assets.find((a) => a.name.endsWith('win64.zip'));
    const linuxDeb = resolvedRelease?.assets.find((a) => a.name.endsWith('amd64.deb'));

    if (heroPrimary) heroPrimary.href = winSetup?.browser_download_url ?? RELEASES_LATEST_PAGE;
    if (heroPortable) heroPortable.href = winZip?.browser_download_url ?? RELEASES_LATEST_PAGE;
    if (heroLinux) heroLinux.href = linuxDeb?.browser_download_url ?? '#download';

    // Hero audience labels
    if (heroAudiences) {
      heroAudiences.innerHTML = pack.hero.audiences.map((a) => `<span>${a}</span>`).join('');
    }

    // Hero human-friendly proof metrics
    if (heroSpecs) {
      heroSpecs.innerHTML = pack.hero.specs
        .map(
          (sp) => `
          <div class="hero-spec">
            <span class="hero-spec-val">${sp.value}</span>
            <span class="hero-spec-lbl">${sp.label}</span>
          </div>
        `
        )
        .join('');
    }

    // Interactive bench quick-try prompts
    pack.bench.prompts.forEach((pr) => {
      const btn = document.querySelector<HTMLButtonElement>(`[data-bench-prompt="${pr.id}"]`);
      if (btn) btn.textContent = pr.label;
    });

    // Persona cards (update in place to preserve ScrollTrigger animations)
    if (personaGrid) {
      const existing = personaGrid.querySelectorAll<HTMLElement>('.persona-card');
      if (existing.length === pack.personas.cards.length) {
        pack.personas.cards.forEach((card, idx) => {
          const el = existing[idx];
          const aud = el.querySelector('.persona-audience');
          const h3 = el.querySelector('h3');
          const p = el.querySelector('.persona-summary');
          const ul = el.querySelector('ul');
          const hint = el.querySelector('.persona-shortcut');
          if (aud) aud.textContent = card.audience;
          if (h3) h3.textContent = card.title;
          if (p) p.textContent = card.summary;
          if (ul) ul.innerHTML = card.highlights.map((h) => `<li>${h}</li>`).join('');
          if (hint) hint.textContent = card.shortcutHint;
        });
      } else {
        personaGrid.innerHTML = pack.personas.cards
          .map(
            (card) => `
            <article class="persona-card persona-card--${card.id}">
              <div class="persona-top">
                <span class="persona-icon">${PERSONA_ICONS[card.id] ?? ''}</span>
                <span class="persona-audience">${card.audience}</span>
              </div>
              <h3>${card.title}</h3>
              <p class="persona-summary">${card.summary}</p>
              <ul>${card.highlights.map((h) => `<li>${h}</li>`).join('')}</ul>
              <div class="persona-shortcut">${card.shortcutHint}</div>
            </article>
          `
          )
          .join('');
      }
    }

    // Speed & Battery pillars (update in place to preserve GSAP ScrollTrigger scrub)
    if (archLayers) {
      const existing = archLayers.querySelectorAll<HTMLElement>('.speed-pillar');
      if (existing.length === pack.architecture.pillars.length) {
        pack.architecture.pillars.forEach((pillar, idx) => {
          const el = existing[idx];
          const h3 = el.querySelector('h3');
          const tagSpan = el.querySelector('.arch-role');
          const detail = el.querySelector('p');
          if (h3) h3.textContent = pillar.title;
          if (tagSpan) tagSpan.textContent = pillar.tag;
          if (detail) detail.textContent = pillar.detail;
        });
      } else {
        archLayers.innerHTML = pack.architecture.pillars
          .map(
            (pillar) => `
            <article class="speed-pillar">
              <div class="speed-pillar-top">
                <h3>${pillar.title}</h3>
                <span class="arch-role">${pillar.tag}</span>
              </div>
              <p>${pillar.detail}</p>
            </article>
          `
          )
          .join('');
      }
    }

    // Everyday footprint comparison bars
    if (compareLedger) {
      compareLedger.innerHTML = pack.architecture.metrics
        .map(
          (m) => `
          <div class="metric-row">
            <div class="metric-label">${m.label}</div>
            <div class="metric-bar-line">
              <span class="metric-bar-tag">Swift note S</span>
              <div class="metric-track"><div class="metric-fill metric-fill--sns" style="transform:scaleX(${m.snsWidthPct / 100})"></div></div>
              <span class="metric-val">${m.snsValue}</span>
            </div>
            <div class="metric-bar-line">
              <span class="metric-bar-tag">Electron</span>
              <div class="metric-track"><div class="metric-fill metric-fill--ref" style="transform:scaleX(${m.electronWidthPct / 100})"></div></div>
              <span class="metric-val metric-val--ref">${m.electronValue}</span>
            </div>
          </div>
        `
        )
        .join('');
    }

    // 1 vs 119 Proportional Footprint Matrix
    if (footprintBlocks && footprintBlocks.childElementCount === 0) {
      const frags: string[] = ['<span class="fp-block fp-block--sns" title="Swift note S (1.6 MB)"></span>'];
      for (let i = 0; i < 119; i++) {
        frags.push('<span class="fp-block fp-block--ref"></span>');
      }
      footprintBlocks.innerHTML = frags.join('');
    }

    // .swnote container archive entries
    if (archiveList) {
      archiveList.innerHTML = pack.format.archiveEntries
        .map(
          (en) => `
          <div class="archive-row">
            <span class="archive-path">${en.path}</span>
            <span class="archive-mode">${en.mode}</span>
            <span class="archive-desc">${en.desc}</span>
          </div>
        `
        )
        .join('');
    }

    // Format interoperability matrix
    if (matrixBody) {
      matrixBody.innerHTML = pack.format.rows
        .map(
          (row) => `
          <tr>
            <td>${row.ext}</td>
            <td>${row.open}</td>
            <td>${row.save}</td>
            <td>${row.drop}</td>
            <td>${row.notes}</td>
          </tr>
        `
        )
        .join('');
    }

    // Packages grid (OS-aware recommendation highlight)
    if (pkgGrid) {
      const recId = detectedOs === 'linux' ? 'linux-deb' : 'win-setup';
      const ordered = [...pack.download.packages].sort((a, b) =>
        a.id === recId ? -1 : b.id === recId ? 1 : 0
      );
      pkgGrid.innerHTML = ordered
        .map((pkg) => {
          const asset = resolvedRelease?.assets.find((a) => a.name.includes(pkg.assetPattern));
          const url = asset?.browser_download_url ?? pkg.fallbackUrl;
          const sizeStr = asset ? formatMb(asset.size) : pkg.size;
          const isRec = pkg.id === recId;
          return `
            <article class="pkg-card${isRec ? ' is-recommended' : ''}">
              <div>
                <div class="pkg-top">
                  <span class="pkg-os">${pkg.os}</span>
                  ${isRec ? `<span class="pkg-rec">${pack.download.recommended}</span>` : ''}
                </div>
                <div class="pkg-title-row">
                  <h3>${pkg.name}</h3>
                  <span class="pkg-size">${sizeStr}</span>
                </div>
                <p class="pkg-desc">${pkg.desc}</p>
              </div>
              <div class="pkg-actions">
                <a class="btn ${isRec ? 'btn-accent' : 'btn-secondary'}" href="${url}" rel="noopener noreferrer">
                  <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="7 10 12 15 17 10"/><line x1="12" y1="15" x2="12" y2="3"/></svg>
                  <span>${pkg.cta}</span>
                </a>
              </div>
            </article>
          `;
        })
        .join('');
    }

    // Changelog list
    if (changelogList) {
      changelogList.innerHTML = pack.download.releases
        .map(
          (r) => `
          <div class="release-row">
            <span class="release-ver">${r.version}</span>
            <span class="release-date">${r.date}</span>
            <div class="release-body">
              <strong>${r.summary}</strong>
              <ul>${r.points.map((pt) => `<li>${pt}</li>`).join('')}</ul>
            </div>
          </div>
        `
        )
        .join('');
    }

    // Comparison Guide cards & FAQ
    if (compareCards) {
      compareCards.innerHTML = pack.compareFaq.cards
        .map(
          (c) => `
          <a class="compare-card" href="${c.href}">
            <span class="compare-badge">${c.badge}</span>
            <h3>${c.title}</h3>
            <p>${c.summary}</p>
            <span class="compare-cta">${pack.compareFaq.ctaLabel} →</span>
          </a>
        `
        )
        .join('');
    }

    if (faqList) {
      faqList.innerHTML = pack.compareFaq.faqs
        .map(
          (f, idx) => `
          <details class="faq-item"${idx === 0 ? ' open' : ''}>
            <summary>${f.question}</summary>
            <p>${f.answer}</p>
          </details>
        `
        )
        .join('');
    }
  };

  const onCopy = async () => {
    const cmd = verifyCmd?.textContent || '';
    if (!cmd) return;
    try {
      await navigator.clipboard.writeText(cmd);
    } catch {
      const ta = document.createElement('textarea');
      ta.value = cmd;
      ta.style.position = 'fixed';
      ta.style.opacity = '0';
      document.body.appendChild(ta);
      ta.select();
      document.execCommand('copy');
      ta.remove();
    }
    if (copyBtn) {
      copyBtn.textContent = getPack().download.copiedBtn;
      setTimeout(() => {
        copyBtn.textContent = getPack().download.copyBtn;
      }, 1800);
    }
  };
  copyBtn?.addEventListener('click', onCopy);

  renderDynamicSections();
  const offLocale = onLocaleChange(renderDynamicSections);

  const controller = new AbortController();
  fetch(RELEASES_API, {
    signal: controller.signal,
    headers: { Accept: 'application/vnd.github+json' },
  })
    .then((res) => (res.ok ? res.json() : null))
    .then((data: GithubRelease | null) => {
      if (data && data.tag_name && Array.isArray(data.assets)) {
        resolvedRelease = data;
        renderDynamicSections();
      }
    })
    .catch(() => {
      // Keep fallback tag & latest releases link
    });

  return () => {
    controller.abort();
    copyBtn?.removeEventListener('click', onCopy);
    offLocale();
  };
}
