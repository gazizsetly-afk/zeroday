// Четыре мини-игры. Каждая получает элемент root и функцию finish(score, text),
// а возвращает функцию остановки: она вызывается, когда игрок закрывает окно.
import { MAILS } from './data.js';

const shuffle = (list) => {
  const a = [...list];
  for (let i = a.length - 1; i > 0; i--) {
    const j = Math.floor(Math.random() * (i + 1));
    [a[i], a[j]] = [a[j], a[i]];
  }
  return a;
};
const nothing = () => {};

function phish(root, finish) {
  const mails = shuffle(MAILS);
  let n = 0, score = 0;

  function show() {
    const m = mails[n];
    root.innerHTML = `
      <p class="g-status"><span>Сообщение ${n + 1} из ${mails.length}</span><span>Очки: ${score}</span></p>
      <article class="mail"><h3>${m.from}</h3><p class="mail-addr">${m.addr}</p><p>${m.text}</p></article>
      <div class="g-actions" id="act">
        <button class="btn red" data-a="1">Это фишинг</button>
        <button class="btn line" data-a="0">Всё в порядке</button>
      </div>
      <div id="why" aria-live="polite"></div>`;
    root.querySelectorAll('[data-a]').forEach((b) => b.addEventListener('click', () => answer(b.dataset.a === '1')));
  }
  function answer(saidBad) {
    const m = mails[n], ok = saidBad === m.bad;
    if (ok) score += 10;
    root.querySelector('#act').remove();
    root.querySelector('#why').innerHTML = `
      <p class="verdict ${ok ? '' : 'is-bad'}"><b>${ok ? 'Верно.' : 'Ошибка.'}</b> ${m.why}</p>
      <button class="btn red" id="next">${n + 1 < mails.length ? 'Дальше' : 'Результат'}</button>`;
    const next = root.querySelector('#next');
    next.focus();
    next.addEventListener('click', () => {
      if (++n < mails.length) show();
      else finish(score, 'Главное правило: проверяй адрес и не поддавайся спешке.');
    });
  }
  show();
  return nothing;
}

function pin(root, finish) {
  const secret = shuffle('0123456789'.split('')).slice(0, 4);
  const max = 8;
  let tries = 0;
  root.innerHTML = `
    <p class="g-status"><span>Код из 4 разных цифр</span><span id="left">Попыток: ${max}</span></p>
    <p class="g-help"><b class="cell hit">5</b> цифра на месте. <b class="cell near">5</b> цифра есть, но место другое. <b class="cell">5</b> такой цифры нет.</p>
    <div id="rows" class="pin-rows" aria-live="polite"></div>
    <form class="pin-form"><label for="guess">Твой код</label>
      <input id="guess" inputmode="numeric" autocomplete="off" maxlength="4" placeholder="0000">
      <button class="btn red">Проверить</button></form>
    <p class="form-error" role="alert"></p>`;
  const input = root.querySelector('#guess'), err = root.querySelector('.form-error');
  input.focus();
  root.querySelector('form').addEventListener('submit', (e) => {
    e.preventDefault();
    const g = input.value.trim();
    if (!/^\d{4}$/.test(g) || new Set(g).size < 4) {
      err.textContent = 'Введи 4 разные цифры.';
      return;
    }
    err.textContent = '';
    tries++;
    const names = { hit: 'на месте', near: 'другое место', '': 'нет' };
    root.querySelector('#rows').insertAdjacentHTML('beforeend', `<p>${[...g].map((d, i) => {
      const c = secret[i] === d ? 'hit' : secret.includes(d) ? 'near' : '';
      return `<b class="cell ${c}" aria-label="${d}: ${names[c]}">${d}</b>`;
    }).join('')}</p>`);
    root.querySelector('#left').textContent = `Попыток: ${max - tries}`;
    input.value = '';
    const lesson = 'У четырёх цифр всего 10 000 вариантов. Компьютер переберёт их мгновенно, поэтому спасает только лимит попыток.';
    if (g === secret.join('')) finish(100 - Math.max(0, tries - 4) * 15, lesson);
    else if (tries === max) finish(0, `Код был ${secret.join('')}. ${lesson}`);
  });
  return nothing;
}

const GLITCH = {
  blink: 'Человек ни разу не моргнул.',
  mouth: 'Губы двигались, когда звука не было.',
  edge: 'Контур лица дрожал и отрывался от шеи.',
  eyes: 'Глаза смотрели в разные стороны.',
};

function deepfake(root, finish) {
  const fakes = shuffle(Object.keys(GLITCH)).slice(0, 3);
  const calls = shuffle([...fakes, '', '']);
  const skins = shuffle(['#d9a184', '#b97a5a', '#e7bda0', '#8d5a41', '#c98f6d']);
  const LIMIT = 15;
  let n = 0, score = 0, raf = 0, start = 0, open = false;

  function show() {
    root.innerHTML = `
      <p class="g-status"><span>Звонок ${n + 1} из ${calls.length}</span><span id="time">${LIMIT} сек.</span><span>Очки: ${score}</span></p>
      <canvas class="call" width="640" height="400" role="img" aria-label="Видеозвонок с нарисованным лицом. Ищи сбои: моргание, губы, контур, взгляд."></canvas>
      <p class="g-help">Смотри на моргание, губы, контур и взгляд. Полоса внизу показывает звук.</p>
      <div class="g-actions" id="act"><button class="btn red" data-a="1">Дипфейк</button><button class="btn line" data-a="0">Настоящий</button></div>
      <div id="why" aria-live="polite"></div>`;
    root.querySelectorAll('[data-a]').forEach((b) => b.addEventListener('click', () => answer(b.dataset.a === '1')));
    start = 0;
    open = true;
    cancelAnimationFrame(raf);
    raf = requestAnimationFrame(frame);
  }

  function answer(saidFake) {
    open = false;
    const g = calls[n], timeout = saidFake === null, ok = !timeout && saidFake === !!g;
    if (ok) score += 20;
    root.querySelector('#act').remove();
    root.querySelector('#why').innerHTML = `
      <p class="verdict ${ok ? '' : 'is-bad'}"><b>${timeout ? 'Время вышло.' : ok ? 'Верно.' : 'Ошибка.'}</b> ${g ? 'Это дипфейк. ' + GLITCH[g] : 'Это был настоящий звонок: сбоев нет.'}</p>
      <button class="btn red" id="next">${n + 1 < calls.length ? 'Следующий звонок' : 'Результат'}</button>`;
    const next = root.querySelector('#next');
    next.focus();
    next.addEventListener('click', () => {
      if (++n < calls.length) show();
      else {
        cancelAnimationFrame(raf);
        finish(score, 'В жизни хороший дипфейк может быть без видимых сбоев. Надёжнее всего прервать звонок и перезвонить самому.');
      }
    });
  }

  function frame(ms) {
    const c = root.querySelector('canvas');
    if (!c) return;
    start ||= ms;
    const t = (ms - start) / 1000;
    if (open) {
      const left = Math.max(0, Math.ceil(LIMIT - t));
      root.querySelector('#time').textContent = `${left} сек.`;
      if (left === 0) answer(null);
    }
    face(c.getContext('2d'), t, calls[n], skins[n], n);
    raf = requestAnimationFrame(frame);
  }
  show();
  return () => cancelAnimationFrame(raf);
}

function face(x, t, glitch, skin, seed) {
  const oval = (cx, cy, rx, ry, color, rot = 0) => {
    x.fillStyle = color;
    x.beginPath();
    x.ellipse(cx, cy, Math.max(rx, 0.1), Math.max(ry, 0.1), rot, 0, 7);
    x.fill();
  };
  const hair = ['#1b1210', '#3a2018', '#0f0f12', '#5b3a22', '#2a1a16'][seed];
  // Человек говорит фразами по 2 секунды с паузами по 1,2 секунды.
  const cycle = t % 3.2, talking = cycle < 2;
  const voice = talking ? Math.abs(Math.sin(t * 9) * Math.sin(t * 4.3 + seed)) : 0;
  const mouth = glitch === 'mouth' ? (talking ? 0 : Math.abs(Math.sin(t * 9))) : voice;

  const bg = x.createLinearGradient(0, 0, 640, 400);
  bg.addColorStop(0, '#2b1717');
  bg.addColorStop(1, '#120a0a');
  x.fillStyle = bg;
  x.fillRect(0, 0, 640, 400);
  x.fillStyle = 'rgba(255,255,255,.04)';
  x.fillRect(430, 40, 150, 190);

  const sway = Math.sin(t * 0.8 + seed) * 6;
  oval(320 + sway, 420, 170, 100, ['#7a1518', '#2d3138', '#d8d2c6', '#3d2222', '#56585e'][seed]);
  x.fillStyle = skin;
  x.fillRect(290 + sway, 250, 60, 90);
  x.fillStyle = 'rgba(0,0,0,.18)';
  x.fillRect(290 + sway, 278, 60, 22);

  x.save();
  x.translate(320 + sway, 185);
  if (glitch === 'edge') {
    x.translate(Math.sin(t * 31) * 3 + (Math.sin(t * 2.1) > 0.55 ? 13 : 0), Math.cos(t * 27) * 2);
    x.strokeStyle = 'rgba(255,255,255,.22)';
    x.lineWidth = 3;
    x.strokeRect(-92, -112, 184, 224);
  }
  x.rotate(Math.sin(t * 0.6) * 0.04);
  oval(0, -26, 94, 104, hair);
  oval(-82, 6, 13, 22, skin);
  oval(82, 6, 13, 22, skin);
  oval(0, 6, 80, 102, skin);
  x.fillStyle = hair;
  x.beginPath();
  x.moveTo(-82, -34);
  x.quadraticCurveTo(-30, -96 + seed * 5, 82, -34);
  x.quadraticCurveTo(70, -112, 0, -112);
  x.quadraticCurveTo(-74, -112, -82, -34);
  x.fill();

  const blinkAt = (t + seed * 0.4) % 2.6;
  const openEye = glitch !== 'blink' && blinkAt > 2.42 ? 0.08 : 1;
  for (const side of [-1, 1]) {
    oval(side * 32, -8, 16, 9 * openEye, '#fff');
    const look = glitch === 'eyes' ? side * 8 : Math.sin(t * 0.7) * 4;
    if (openEye === 1) {
      oval(side * 32 + look, -8, 7, 7, '#33221b');
      oval(side * 32 + look + 2, -10, 2, 2, '#fff');
    }
    x.fillStyle = hair;
    x.fillRect(side * 32 - 18, -32, 36, 5);
  }
  x.strokeStyle = 'rgba(0,0,0,.28)';
  x.lineWidth = 3;
  x.beginPath();
  x.moveTo(2, 0);
  x.lineTo(-7, 28);
  x.lineTo(6, 30);
  x.stroke();
  oval(0, 58, 24, 5 + mouth * 13, '#7c2a2a');
  if (mouth > 0.25) oval(0, 58, 17, mouth * 9, '#2a0a0a');
  x.restore();

  for (let i = 0; i < 40; i++) {
    const bar = 3 + voice * 26 * Math.abs(Math.sin(i * 1.7 + t * 12));
    x.fillStyle = '#ff3b32';
    x.fillRect(200 + i * 6, 378 - bar, 3, bar);
  }
}

function firewall(root, finish) {
  root.innerHTML = `
    <p class="g-status"><span id="time">45 сек.</span><span id="pts">Поймано: 0</span><span id="hp">Защита: 5</span></p>
    <canvas class="arcade" width="720" height="420" role="img" aria-label="Поле игры Файрвол"></canvas>
    <p class="g-help">Двигай щит мышью, пальцем или стрелками. Лови красные вирусы, пропускай белые файлы.</p>`;
  const c = root.querySelector('canvas'), x = c.getContext('2d');
  const W = 720, H = 420, LIMIT = 45, NEED = 32;
  const keys = {};
  let raf = 0, last = 0, t = 0, spawn = 0, caught = 0, hp = 5, sx = W / 2, flash = 0, items = [];

  const key = (e) => {
    if (e.key !== 'ArrowLeft' && e.key !== 'ArrowRight') return;
    keys[e.key] = e.type === 'keydown';
    e.preventDefault();
  };
  addEventListener('keydown', key);
  addEventListener('keyup', key);
  c.addEventListener('pointermove', (e) => {
    const r = c.getBoundingClientRect();
    sx = ((e.clientX - r.left) / r.width) * W;
  });
  const stop = () => {
    cancelAnimationFrame(raf);
    removeEventListener('keydown', key);
    removeEventListener('keyup', key);
  };

  function loop(ms) {
    const dt = Math.min((ms - (last || ms)) / 1000, 0.05);
    last = ms;
    t += dt;
    spawn -= dt;
    flash = Math.max(0, flash - dt * 3);
    if (spawn <= 0) {
      items.push({ x: 40 + Math.random() * (W - 80), y: -20, v: 130 + t * 4 + Math.random() * 60, bad: Math.random() < 0.65, a: Math.random() * 6 });
      spawn = Math.max(0.42, 0.95 - t * 0.012);
    }
    if (keys.ArrowLeft) sx -= 560 * dt;
    if (keys.ArrowRight) sx += 560 * dt;
    sx = Math.max(55, Math.min(W - 55, sx));

    items = items.filter((i) => {
      const before = i.y;
      i.y += i.v * dt;
      if (before < 372 && i.y >= 372 && Math.abs(i.x - sx) < 68) {
        if (i.bad) caught++;
        else { hp--; flash = 1; }
        return false;
      }
      if (i.y > H + 20) {
        if (i.bad) { hp--; flash = 1; }
        return false;
      }
      return true;
    });

    x.fillStyle = '#0b0707';
    x.fillRect(0, 0, W, H);
    x.strokeStyle = 'rgba(255,60,50,.12)';
    x.lineWidth = 1;
    for (let i = 0; i <= 12; i++) {
      x.beginPath();
      x.moveTo(i * 60, 0);
      x.lineTo(i * 60, H);
      x.stroke();
    }
    for (const i of items) {
      x.save();
      x.translate(i.x, i.y);
      if (i.bad) {
        x.rotate(i.a + t * 2);
        x.strokeStyle = x.fillStyle = '#ff332c';
        x.lineWidth = 3;
        for (let k = 0; k < 8; k++) {
          x.rotate(Math.PI / 4);
          x.beginPath();
          x.moveTo(0, 8);
          x.lineTo(0, 18);
          x.stroke();
        }
        x.beginPath();
        x.arc(0, 0, 11, 0, 7);
        x.fill();
      } else {
        x.fillStyle = '#ece7dd';
        x.beginPath();
        x.moveTo(-11, -14);
        x.lineTo(5, -14);
        x.lineTo(11, -8);
        x.lineTo(11, 14);
        x.lineTo(-11, 14);
        x.fill();
        x.fillStyle = '#0b0707';
        for (let k = 0; k < 3; k++) x.fillRect(-6, -4 + k * 6, 12, 2);
      }
      x.restore();
    }
    x.fillStyle = '#fff';
    x.beginPath();
    x.moveTo(sx - 55, 372);
    x.lineTo(sx + 55, 372);
    x.lineTo(sx + 43, 386);
    x.lineTo(sx - 43, 386);
    x.fill();
    if (flash) {
      x.fillStyle = `rgba(227,23,27,${flash * 0.35})`;
      x.fillRect(0, 0, W, H);
    }

    root.querySelector('#time').textContent = `${Math.max(0, Math.ceil(LIMIT - t))} сек.`;
    root.querySelector('#pts').textContent = `Поймано: ${caught}`;
    root.querySelector('#hp').textContent = `Защита: ${Math.max(hp, 0)}`;
    if (hp <= 0 || t >= LIMIT) {
      stop();
      const score = Math.min(100, Math.round((caught / NEED) * 100));
      finish(score, hp <= 0
        ? 'Защита пробита. Настоящий файрвол тоже должен и ловить угрозы, и не мешать полезным данным.'
        : 'Сеть выстояла. Файрвол решает, какие данные пропустить, но от фишинга он не спасёт.');
      return;
    }
    raf = requestAnimationFrame(loop);
  }
  raf = requestAnimationFrame(loop);
  return stop;
}

export const PLAY = { phish, pin, deepfake, firewall };
