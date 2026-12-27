import gsap from 'gsap';

export function initVectorLoupe(): () => void {
  const stage = document.getElementById('loupe-stage');
  const lens = document.getElementById('loupe-lens');
  const vectorInner = document.getElementById('loupe-zoom-vector');
  const rasterInner = document.getElementById('loupe-zoom-raster');

  if (!stage || !lens || !vectorInner || !rasterInner) return () => {};

  const xTo = gsap.quickTo(lens, 'x', { duration: 0.18, ease: 'power3.out' });
  const yTo = gsap.quickTo(lens, 'y', { duration: 0.18, ease: 'power3.out' });

  const LENS_R = 88;
  const ZOOM = 4.2;

  const updateZoomContent = (localX: number, localY: number, stageW: number, stageH: number) => {
    const cx = Math.max(LENS_R * 0.65, Math.min(stageW - LENS_R * 0.65, localX));
    const cy = Math.max(LENS_R * 0.65, Math.min(stageH - LENS_R * 0.65, localY));

    xTo(cx - LENS_R);
    yTo(cy - LENS_R);

    // Align magnified vector & raster layers inside the 176x176 circular lens
    const tx = LENS_R - cx * ZOOM;
    const ty = LENS_R - cy * ZOOM;
    const transform = `translate(${tx.toFixed(1)}px, ${ty.toFixed(1)}px) scale(${ZOOM})`;
    vectorInner.style.width = `${stageW}px`;
    vectorInner.style.height = `${stageH}px`;
    vectorInner.style.transform = transform;

    // Raster side simulates low-DPI bitmap upscaling (scaled down 4x then upscaled pixelated)
    rasterInner.style.width = `${stageW}px`;
    rasterInner.style.height = `${stageH}px`;
    rasterInner.style.transform = transform;
  };

  const centerLens = () => {
    const rect = stage.getBoundingClientRect();
    if (rect.width > 0 && rect.height > 0) {
      updateZoomContent(rect.width * 0.52, rect.height * 0.48, rect.width, rect.height);
    }
  };

  const onPointerMove = (e: PointerEvent) => {
    const rect = stage.getBoundingClientRect();
    updateZoomContent(e.clientX - rect.left, e.clientY - rect.top, rect.width, rect.height);
  };

  stage.addEventListener('pointermove', onPointerMove);
  stage.addEventListener('pointerdown', onPointerMove);
  window.addEventListener('resize', centerLens);
  requestAnimationFrame(centerLens);

  return () => {
    stage.removeEventListener('pointermove', onPointerMove);
    stage.removeEventListener('pointerdown', onPointerMove);
    window.removeEventListener('resize', centerLens);
  };
}
