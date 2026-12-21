// Светящаяся медуза на главной: рисуется кодом на canvas, без картинок.
export function jellyfish(canvas) {
  const ctx = canvas.getContext('2d');
  const still = matchMedia('(prefers-reduced-motion: reduce)').matches;
  const pointer = { x: 0, y: 0 };
  let w = 0, h = 0, raf = 0, visible = true, lean = 0, lift = 0;

  const strands = Array.from({ length: 34 }, (_, i) => ({
    x: (i / 33) * 2 - 1, phase: Math.random() * 6.28, len: 0.65 + Math.random() * 0.6, arm: i % 5 === 2,
  }));
  const dust = Array.from({ length: 60 }, () => ({ x: Math.random(), y: Math.random(), s: Math.random() * 1.6 + 0.4 }));

  function resize() {
    const r = canvas.getBoundingClientRect(), d = Math.min(devicePixelRatio || 1, 2);
    w = r.width; h = r.height;
    canvas.width = w * d; canvas.height = h * d;
    ctx.setTransform(d, 0, 0, d, 0, 0);
    if (still) draw(1200);
  }

  function line(points, width, alpha, color) {
    ctx.beginPath();
    points.forEach(([x, y], i) => (i ? ctx.lineTo(x, y) : ctx.moveTo(x, y)));
    ctx.strokeStyle = `rgba(${color},${alpha})`;
    ctx.lineWidth = width;
    ctx.stroke();
  }

  function draw(ms) {
    const t = ms / 1000;
    const pulse = Math.sin(t * 1.5);
    const R = Math.min(w * 0.27, h * 0.29);
    lean += (pointer.x * 0.12 - lean) * 0.04;
    lift += (pointer.y * 14 - lift) * 0.04;

    ctx.clearRect(0, 0, w, h);
    ctx.save();
    ctx.globalCompositeOperation = 'lighter';
    for (const p of dust) {
      ctx.fillStyle = `rgba(255,60,40,${0.15 + 0.2 * Math.sin(t + p.x * 20) ** 2})`;
      ctx.fillRect(p.x * w, ((p.y - t * 0.008 * p.s) % 1 + 1) % 1 * h, p.s, p.s);
    }
    ctx.translate(w * 0.52, h * 0.42 + Math.sin(t * 0.7) * 8 + lift);
    ctx.rotate(0.24 + lean + Math.sin(t * 0.4) * 0.04);

    const glow = ctx.createRadialGradient(0, -R * 0.3, 0, 0, -R * 0.2, R * 1.9);
    glow.addColorStop(0, 'rgba(255,40,25,.42)');
    glow.addColorStop(0.45, 'rgba(200,10,10,.16)');
    glow.addColorStop(1, 'rgba(120,0,0,0)');
    ctx.fillStyle = glow;
    ctx.fillRect(-R * 2, -R * 2.2, R * 4, R * 4);

    // Щупальца
    for (const s of strands) {
      const pts = [], L = R * 2.3 * s.len;
      for (let j = 0; j <= 34; j++) {
        const u = j / 34;
        const sway = Math.sin(u * 7 - t * 1.7 + s.phase) * R * (s.arm ? 0.16 : 0.1) * u;
        pts.push([s.x * R * (0.9 + pulse * 0.05) * (1 - u * 0.55) + sway - u * u * R * 0.35,
          R * 0.12 + Math.sqrt(1 - s.x * s.x) * R * 0.12 + u * L]);
      }
      if (s.arm) {
        for (let k = -2; k <= 2; k++)
          line(pts.map(([x, y], j) => [x + k * 4 * Math.sin(j * 0.9 + k + t), y]), 1.6, 0.3, '255,50,35');
        line(pts, 14, 0.06, '255,30,20');
      } else {
        line(pts, 0.9, 0.55, '255,70,50');
        line(pts, 5, 0.06, '255,30,20');
      }
    }

    // Купол
    const top = (a, v) => {
      const r = R * Math.sin(v * Math.PI / 2 * 1.06) * (1 + 0.07 * pulse * v);
      return [Math.cos(a) * r, -R * 0.82 * Math.cos(v * Math.PI / 2 * 1.06) * (1 - 0.05 * pulse) + Math.sin(a) * r * 0.24];
    };
    ctx.beginPath();
    for (let i = 0; i <= 40; i++) {
      const x = -1 + i / 20;
      ctx.lineTo(x * R * (1 + 0.07 * pulse), -Math.sqrt(1 - x * x) * R * 0.84);
    }
    ctx.ellipse(0, 0, R * (1 + 0.07 * pulse), R * 0.24, 0, 0, Math.PI);
    const skin = ctx.createRadialGradient(-R * 0.25, -R * 0.55, 0, 0, -R * 0.2, R * 1.1);
    skin.addColorStop(0, 'rgba(255,120,90,.62)');
    skin.addColorStop(0.5, 'rgba(225,20,20,.42)');
    skin.addColorStop(1, 'rgba(255,40,30,.55)');
    ctx.globalCompositeOperation = 'source-over'; // плотная основа закрывает буквы за куполом
    ctx.fillStyle = 'rgba(70,4,6,.9)';
    ctx.fill();
    ctx.globalCompositeOperation = 'lighter';
    ctx.fillStyle = skin;
    ctx.fill();
    for (let i = 0; i < 48; i++) {
      const a = (i / 48) * Math.PI * 2, pts = [];
      for (let v = 0; v <= 1.001; v += 0.08) pts.push(top(a, v));
      line(pts, 1, Math.sin(a) > 0 ? 0.42 : 0.16, '255,110,80');
    }
    for (const v of [0.35, 0.62, 0.85, 1]) {
      const pts = [];
      for (let i = 0; i <= 72; i++) {
        const p = top((i / 72) * Math.PI * 2, v);
        if (v === 1) p[1] += Math.sin(i * 1.4 + t * 2) * 3;
        pts.push(p);
      }
      line(pts, v === 1 ? 2.4 : 0.8, v === 1 ? 0.8 : 0.3, '255,130,100');
    }
    ctx.restore();
  }

  function loop(ms) {
    if (visible) draw(ms);
    raf = requestAnimationFrame(loop);
  }
  const move = (e) => {
    pointer.x = (e.clientX / innerWidth) * 2 - 1;
    pointer.y = (e.clientY / innerHeight) * 2 - 1;
  };
  const sizeWatch = new ResizeObserver(resize);
  sizeWatch.observe(canvas);
  const viewWatch = new IntersectionObserver(([e]) => { visible = e.isIntersecting; });
  viewWatch.observe(canvas);
  if (!still) {
    addEventListener('pointermove', move);
    raf = requestAnimationFrame(loop);
  }
  return () => {
    cancelAnimationFrame(raf);
    sizeWatch.disconnect();
    viewWatch.disconnect();
    removeEventListener('pointermove', move);
  };
}
