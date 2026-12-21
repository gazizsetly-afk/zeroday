import { THREATS, SOS, CHECKS, GAMES, RANKS } from './data.js';
import { PLAY } from './games.js';
import { jellyfish } from './hero.js';

const $ = (s, root = document) => root.querySelector(s);
const $$ = (s, root = document) => [...root.querySelectorAll(s)];
const esc = (s) => String(s).replace(/[&<>"']/g, (c) => `&#${c.charCodeAt(0)};`);
const wait = (ms) => new Promise((r) => setTimeout(r, ms));
const calm = matchMedia('(prefers-reduced-motion: reduce)').matches;
const main = $('#main'), dialog = $('#dialog'), shutter = $('#shutter');

let user = null;          // данные вошедшего пользователя или null
let leavePage = () => {}; // останавливает анимации текущей страницы
let stopGame = () => {};
let pending = null;       // результат гостя: сохранится после входа

// ---------- Связь с сервером на C++ ----------

async function api(path, data) {
  let res;
  try {
    res = await fetch('/api/' + path, data ? { method: 'POST', body: new URLSearchParams(data) } : undefined);
  } catch {
    throw new Error('Сервер не отвечает. Подожди минуту и попробуй ещё раз.');
  }
  const body = await res.json();
  if (!res.ok) throw new Error(body.error);
  if ('user' in body) {
    user = body.user;
    drawAccount();
  }
  return body;
}

let toastTimer;
function toast(text) {
  const t = $('#toast');
  t.textContent = text;
  t.classList.add('on');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => t.classList.remove('on'), 3500);
}

// ---------- Общие части ----------

const plural = (n, one, few, many) => {
  const a = n % 10, b = n % 100;
  return a === 1 && b !== 11 ? one : a > 1 && a < 5 && (b < 12 || b > 14) ? few : many;
};
const points = (n) => `${n} ${plural(n, 'очко', 'очка', 'очков')}`;
const rank = (n) => RANKS.filter(([min]) => n >= min).pop()[1];
const art = (t) => `<svg class="art" viewBox="0 0 200 180" aria-hidden="true">${t.art}</svg>`;

// Рваный край между тёмной и светлой частью
function torn(kind, seed = 3) {
  let d = 'M0 0', y = 30, s = seed;
  const rnd = () => ((s = (s * 16807) % 2147483647) / 2147483647);
  for (let i = 0; i < 9; i++) rnd();
  for (let x = 0; x <= 1440; x += 9 + rnd() * 20) {
    y += (rnd() - 0.5) * 24 + (46 + Math.sin(x / 170 + seed) * 26 - y) * 0.2;
    d += `L${x.toFixed(0)} ${Math.max(4, Math.min(88, y)).toFixed(0)}`;
  }
  return `<svg class="torn ${kind}" viewBox="0 0 1440 90" preserveAspectRatio="none" aria-hidden="true"><path d="${d}L1440 40V0z"/></svg>`;
}

const threatCard = (t) => `
  <button class="card" data-threat="${t.id}">
    ${art(t)}<span class="card-name">${t.name}</span><span class="card-text">${t.short}</span>
  </button>`;

const gameRow = (g) => `
  <button class="game" data-game="${g.id}">
    <span class="game-name">${g.name}</span><span class="game-text">${g.text}</span>
    <span class="game-best">${user && user.scores[g.id] !== undefined ? `Рекорд ${user.scores[g.id]}` : g.skill}</span>
    <span class="game-go">Играть</span>
  </button>`;

const pageHead = (title, text) => `<div class="page-head wrap"><h1>${title}</h1><p>${text}</p></div>`;

// ---------- Страницы ----------

const pages = {
  '': {
    title: 'Главная',
    html: () => `
      <section class="hero">
        <h1>ZERODAY</h1>
        <canvas id="jelly" aria-hidden="true"></canvas>
        <div class="hero-text">
          <p class="lead">Угрозы в сети живые. Научись видеть их раньше, чем они увидят тебя.</p>
          <div class="row"><a class="btn red" href="#/games">Начать игру</a><a class="btn line" href="#/threats">Смотреть угрозы</a></div>
        </div>
        <p class="hero-note">Zero-day: уязвимость, о которой ещё никто не знает. На защиту есть ноль дней.</p>
      </section>
      <section class="paper">
        ${torn('dark')}
        <div class="slogan wrap" aria-label="Угроза не видна, пока ты не кликнул">
          <span>Угроза</span><em>не видна,</em><span>пока ты</span><em>не кликнул.</em>
        </div>
        <div class="wrap block">
          <div class="split"><h2>Что тебе угрожает</h2><a href="#/threats">Все угрозы</a></div>
          <div class="cards">${THREATS.slice(0, 4).map(threatCard).join('')}</div>
        </div>
        ${torn('dark flip', 11)}
      </section>
      <section class="wrap block">
        <div class="split"><h2>Тренируйся в игре, а не на своих ошибках</h2></div>
        <div class="games">${GAMES.map(gameRow).join('')}</div>
      </section>
      <section class="alarm">
        <div class="wrap"><h2>Уже взломали?</h2><p>Первые минуты решают многое. Открой план и делай по шагам.</p><a class="btn white" href="#/sos">Открыть SOS</a></div>
      </section>`,
    init: () => jellyfish($('#jelly')),
  },

  threats: {
    title: 'Угрозы',
    html: () => `${pageHead('Угрозы', 'Восемь способов, которыми атакуют обычных людей. Открой карточку и узнай, как это работает.')}
      <section class="paper">${torn('dark', 5)}<div class="wrap block"><div class="cards">${THREATS.map(threatCard).join('')}</div></div></section>`,
  },

  solutions: {
    title: 'Решения',
    html: () => `${pageHead('Решения', 'Выбери угрозу и открой план защиты. Каждый план состоит из четырёх действий.')}
      <section class="wrap block folds">${THREATS.map((t) => `
        <details name="fix"><summary>${t.name}<span>${t.short}</span></summary>
          <div class="fold-body">${art(t)}<ol class="steps">${t.fix.map((f) => `<li>${f}</li>`).join('')}</ol></div>
        </details>`).join('')}</section>`,
  },

  games: {
    title: 'Игры',
    html: () => `${pageHead('Игры', 'В каждой игре можно набрать до 100 очков. В рейтинг идёт лучший результат.')}
      <section class="wrap block"><div class="games big">${GAMES.map(gameRow).join('')}</div>
      ${user ? '' : '<p class="hint">Играть можно без аккаунта. Чтобы очки попали в рейтинг, <a href="#/login">войди или зарегистрируйся</a>.</p>'}</section>`,
  },

  check: {
    title: 'Проверка',
    html: () => `${pageHead('Проверка', 'Узнай, насколько крепкий у тебя пароль и что ещё стоит закрыть.')}
      <section class="paper">${torn('dark', 8)}<div class="wrap block two">
        <div><h2>Пароль</h2>
          <label for="pw">Введи похожий пароль, а не настоящий</label>
          <div class="field"><input id="pw" type="password" autocomplete="off" spellcheck="false"><button class="btn ink" id="eye" type="button">Показать</button></div>
          <div class="meter" id="meter"><i></i><i></i><i></i><i></i></div>
          <p class="meter-text" id="meter-text" aria-live="polite">Проверка идёт в браузере. Пароль никуда не отправляется.</p>
          <ul class="advice" id="advice"></ul>
        </div>
        <div><h2>Чек-лист</h2><p id="check-count" aria-live="polite"></p>
          <div class="checks">${CHECKS.map((c, i) => `<label><input type="checkbox" data-check="${i}"><span>${c}</span></label>`).join('')}</div>
          <p class="hint">${user ? 'Отметки сохраняются в твоём профиле.' : 'Отметки хранятся в этом браузере. <a href="#/login">Войди</a>, чтобы сохранить их в профиле.'}</p>
        </div></div></section>`,
    init: initCheck,
  },

  sos: {
    title: 'SOS',
    html: () => `${pageHead('SOS', 'Что случилось? Выбери ситуацию и отмечай шаги по порядку.')}
      <section class="wrap block sos">
        <div class="tabs" role="tablist" aria-label="Ситуации">${SOS.map((s, i) => `<button role="tab" id="tab${i}" aria-controls="sos-body" data-sos="${i}">${s.name}</button>`).join('')}</div>
        <div id="sos-body" role="tabpanel" tabindex="0"></div>
      </section>`,
    init: () => {
      const tabs = $$('[data-sos]');
      const pick = (i, focus) => {
        tabs.forEach((b, k) => {
          b.setAttribute('aria-selected', k === i);
          b.tabIndex = k === i ? 0 : -1;
        });
        if (focus) tabs[i].focus();
        $('#sos-body').setAttribute('aria-labelledby', `tab${i}`);
        $('#sos-body').innerHTML = `<h2>${SOS[i].name}</h2><div class="checks">${SOS[i].steps.map((s) => `<label><input type="checkbox"><span>${s}</span></label>`).join('')}</div>`;
      };
      tabs.forEach((b, i) => {
        b.addEventListener('click', () => pick(i));
        b.addEventListener('keydown', (e) => {
          const step = { ArrowRight: 1, ArrowDown: 1, ArrowLeft: -1, ArrowUp: -1 }[e.key];
          if (!step) return;
          e.preventDefault();
          pick((i + step + tabs.length) % tabs.length, true);
        });
      });
      pick(0);
    },
  },

  rating: {
    title: 'Рейтинг',
    html: () => `${pageHead('Рейтинг', 'Сумма лучших результатов в четырёх играх. Максимум 400 очков.')}
      <section class="wrap block" id="board" aria-live="polite"><p class="hint">Загружаю таблицу.</p></section>`,
    init: async () => {
      const board = $('#board');
      try {
        const { players } = await api('leaderboard');
        board.innerHTML = players.length
          ? `<table><thead><tr><th>Место</th><th>Игрок</th><th>Ранг</th><th>Игр</th><th>Очки</th></tr></thead><tbody>${players.map((p, i) => `
            <tr${user && user.name === p.name ? ' class="me"' : ''}><td>${i + 1}</td><td>${esc(p.name)}</td><td>${rank(p.points)}</td><td>${p.games} из 4</td><td>${p.points}</td></tr>`).join('')}</tbody></table>`
          : '<div class="empty"><h2>Первое место свободно</h2><p>Пока никто не набрал очков. Сыграй и займи верхнюю строчку.</p><a class="btn red" href="#/games">К играм</a></div>';
      } catch (e) {
        board.innerHTML = `<p class="form-error">${esc(e.message)}</p>`;
      }
    },
  },

  profile: {
    title: 'Профиль',
    html: () => {
      if (!user) return pages.login.html();
      const done = CHECKS.filter((_, i) => user.checks & (1 << i)).length;
      const next = RANKS.find(([min]) => min > user.points);
      const awards = [
        ['Первый бой', 'Сыграй в любую игру', user.plays > 0],
        ['Без ошибок', 'Набери 100 очков в одной игре', Object.values(user.scores).includes(100)],
        ['Универсал', 'Попробуй все четыре игры', Object.keys(user.scores).length === 4],
        ['Крепость', 'Закрой весь чек-лист', done === CHECKS.length],
      ];
      return `<div class="page-head wrap"><h1>${esc(user.name)}</h1><p>${rank(user.points)}, ${points(user.points)}. ${next ? `До ранга «${next[1]}» осталось ${next[0] - user.points}.` : 'Это высший ранг.'}</p></div>
        <section class="wrap block">
          <h2>Лучшие результаты</h2>
          <div class="bars">${GAMES.map((g) => `<div><b>${g.name}</b><div class="bar"><i style="height:${user.scores[g.id] || 0}%"></i><span>${user.scores[g.id] ?? 0}</span></div></div>`).join('')}</div>
          <h2>Достижения</h2>
          <ul class="awards">${awards.map(([n, t, ok]) => `<li class="${ok ? 'ok' : ''}"><b>${n}</b><span>${t}</span><small>${ok ? 'Получено' : 'Не получено'}</small></li>`).join('')}</ul>
          <p class="hint">Чек-лист безопасности: ${done} из ${CHECKS.length}. <a href="#/check">Открыть</a></p>
          <button class="btn line" id="logout">Выйти из аккаунта</button>
        </section>`;
    },
    init: () => {
      if (!user) return pages.login.init();
      $('#logout').addEventListener('click', async () => {
        try {
          await api('logout', {});
          toast('Ты вышел из аккаунта');
          location.hash = '#/';
        } catch (e) { toast(e.message); }
      });
    },
  },

  login: {
    title: 'Вход',
    html: () => `<section class="auth wrap">
      <div class="auth-side"><h1>Займи место в сети</h1><p>Аккаунт хранит очки, рекорды и чек-лист. Почта и телефон не нужны.</p><p>Это учебный сайт: аккаунты могут удаляться. Придумай отдельный пароль, который нигде не используешь.</p></div>
      <div class="auth-box">
        <div class="tabs" role="group" aria-label="Вход или регистрация"><button data-mode="login">Вход</button><button data-mode="register">Регистрация</button></div>
        <form id="auth" novalidate>
          <label for="name">Имя</label><input id="name" name="username" autocomplete="username" maxlength="20" spellcheck="false" aria-describedby="auth-tip">
          <label for="pass">Пароль</label><input id="pass" name="password" type="password" maxlength="128" aria-describedby="auth-tip">
          <div id="again-box"><label for="again">Повтори пароль</label><input id="again" type="password" autocomplete="new-password" maxlength="128"></div>
          <p class="hint" id="auth-tip"></p><p class="form-error" role="alert"></p>
          <button class="btn red" id="auth-go"></button>
        </form>
      </div></section>`,
    init: initAuth,
  },
};

// ---------- Вход и регистрация ----------

function initAuth() {
  let mode = 'login';
  const form = $('#auth'), err = $('.form-error', form), go = $('#auth-go');
  const set = (m) => {
    mode = m;
    const reg = m === 'register';
    $$('[data-mode]').forEach((b) => b.setAttribute('aria-pressed', b.dataset.mode === m));
    $('#again-box').hidden = !reg;
    $('#pass').autocomplete = reg ? 'new-password' : 'current-password';
    $('#auth-tip').textContent = reg ? 'Имя: латинские буквы, цифры и _, от 3 символов. Пароль: от 8 символов.' : '';
    go.textContent = reg ? 'Создать аккаунт' : 'Войти';
    err.textContent = '';
  };
  $$('[data-mode]').forEach((b) => b.addEventListener('click', () => set(b.dataset.mode)));
  set('login');

  form.addEventListener('submit', async (e) => {
    e.preventDefault();
    const username = $('#name').value.trim(), password = $('#pass').value;
    err.textContent = '';
    if (!username || !password) { err.textContent = 'Заполни имя и пароль.'; return; }
    if (mode === 'register' && password !== $('#again').value) { err.textContent = 'Пароли не совпадают.'; return; }
    go.disabled = true;
    try {
      await api(mode, { username, password });
      let text = mode === 'register' ? `Аккаунт создан. Привет, ${user.name}!` : `С возвращением, ${user.name}!`;
      if (pending) {
        await api('score', pending);
        text += ' Очки сохранены.';
        pending = null;
      }
      toast(text);
      if (location.hash === '#/profile') route();
      else location.hash = '#/profile';
    } catch (e2) {
      err.textContent = e2.message;
      go.disabled = false;
    }
  });
}

// ---------- Проверка пароля и чек-лист ----------

function judge(p) {
  const low = p.toLowerCase(), advice = [];
  const pool = (/[a-z]/.test(p) && 26) + (/[A-Z]/.test(p) && 26) + (/\d/.test(p) && 10) + (/[а-яё]/i.test(p) && 33) + (/[^a-zа-яё\d]/i.test(p) && 32);
  let size = p.length;
  if (/(password|qwerty|admin|welcome|пароль|йцукен|iloveyou|dragon|minecraft|roblox)/.test(low)) { size -= 6; advice.push('Убери популярное слово: такие проверяют первыми.'); }
  if (/(0123|1234|2345|3456|4567|5678|6789|abcd|qwer|asdf)/.test(low)) { size -= 3; advice.push('Убери последовательность вроде 1234 или qwer.'); }
  if (/(.)\1{2}/.test(p)) { size -= 2; advice.push('Не повторяй один символ подряд.'); }
  if (/(19|20)\d\d/.test(p)) { size -= 2; advice.push('Не используй год: его легко угадать.'); }
  if (p.length < 14) advice.push('Сделай длиннее. Фраза из 4–5 случайных слов подойдёт.');
  const bits = Math.max(size, 1) * Math.log2(Math.max(pool, 2));
  const sec = 2 ** bits / 2 / 1e10; // 10 миллиардов попыток в секунду
  const units = [[31557600, 'год', 'года', 'лет'], [86400, 'день', 'дня', 'дней'], [3600, 'час', 'часа', 'часов'], [60, 'минуту', 'минуты', 'минут'], [1, 'секунду', 'секунды', 'секунд']];
  let time = 'меньше чем за секунду';
  if (sec > 31557600 * 1e6) time = 'больше чем за миллион лет';
  else {
    const u = units.find(([n]) => sec >= n);
    if (u) { const n = Math.round(sec / u[0]); time = `примерно за ${n.toLocaleString('ru')} ${plural(n, u[1], u[2], u[3])}`; }
  }
  return { level: bits < 36 ? 1 : bits < 56 ? 2 : bits < 76 ? 3 : 4, time, advice };
}

function initCheck() {
  const pw = $('#pw'), eye = $('#eye');
  eye.addEventListener('click', () => {
    const hidden = pw.type === 'password';
    pw.type = hidden ? 'text' : 'password';
    eye.textContent = hidden ? 'Скрыть' : 'Показать';
  });
  pw.addEventListener('input', () => {
    const r = pw.value ? judge(pw.value) : null;
    $('#meter').dataset.level = r ? r.level : 0;
    $('#meter-text').textContent = r
      ? `${['', 'Слабый', 'Средний', 'Хороший', 'Отличный'][r.level]} пароль. Простой перебор найдёт его ${r.time}. Оценка приблизительная.`
      : 'Проверка идёт в браузере. Пароль никуда не отправляется.';
    $('#advice').innerHTML = r ? r.advice.map((a) => `<li>${a}</li>`).join('') : '';
  });

  let mask = user ? user.checks : Number(localStorage.getItem('zd_checks')) || 0;
  const boxes = $$('[data-check]');
  const count = () => { $('#check-count').textContent = `Готово ${boxes.filter((b) => b.checked).length} из ${CHECKS.length}`; };
  let queue = Promise.resolve();
  boxes.forEach((b, i) => {
    b.checked = Boolean(mask & (1 << i));
    b.addEventListener('change', () => {
      mask ^= 1 << i;
      count();
      if (!user) { localStorage.setItem('zd_checks', mask); return; }
      const checks = mask; // запросы идут по очереди, чтобы последняя отметка победила
      queue = queue.then(() => api('checks', { checks })).catch((e) => toast(e.message));
    });
  });
  count();
}

// ---------- Окно: открыть и закрыть ----------

function openDialog(title, wide) {
  stopGame();
  stopGame = () => {};
  $('#dialog-title').textContent = title;
  $('#dialog-body').innerHTML = '';
  dialog.classList.toggle('wide', Boolean(wide));
  dialog.classList.remove('closing');
  if (!dialog.open) dialog.showModal();
  dialog.scrollTop = 0;
  return $('#dialog-body');
}

async function closeDialog() {
  if (!dialog.open || dialog.classList.contains('closing')) return;
  stopGame();
  stopGame = () => {};
  dialog.classList.add('closing');
  await wait(calm ? 0 : 240);
  if (dialog.classList.contains('closing')) dialog.close();
}
$('#dialog-close').addEventListener('click', closeDialog);
dialog.addEventListener('cancel', (e) => { e.preventDefault(); closeDialog(); });
dialog.addEventListener('click', (e) => { if (e.target === dialog) closeDialog(); });

function showThreat(id) {
  const t = THREATS.find((x) => x.id === id);
  openDialog('Угроза').innerHTML = `
    <div class="threat">${art(t)}<div><h2>${t.name}</h2><p>${t.how}</p>
      <h3>Как заметить</h3><ul>${t.signs.map((s) => `<li>${s}</li>`).join('')}</ul>
      <h3>Как защититься</h3><ol class="steps">${t.fix.map((s) => `<li>${s}</li>`).join('')}</ol></div></div>`;
}

function playGame(id) {
  const g = GAMES.find((x) => x.id === id);
  const root = openDialog(g.name, true);
  stopGame = PLAY[id](root, async (score, text) => {
    stopGame();
    stopGame = () => {};
    root.innerHTML = `<div class="result"><p class="result-num">${score}</p><h2>${score >= 80 ? 'Отличная защита' : score >= 50 ? 'Неплохо, но есть дыры' : 'Тебя бы взломали'}</h2>
      <p>${text}</p><p class="hint" id="saved" role="status"></p>
      <div class="g-actions"><button class="btn red" id="again-game">Ещё раз</button><button class="btn line" id="done">Закрыть</button></div></div>`;
    $('#again-game').addEventListener('click', () => playGame(id));
    $('#again-game').focus();
    $('#done').addEventListener('click', closeDialog);
    const saved = $('#saved');
    const guest = () => {
      pending = { game: id, score };
      saved.innerHTML = '<a href="#/login">Войди или зарегистрируйся</a>, и этот результат сохранится.';
    };
    if (!user) return guest();
    const before = user.scores[id];
    try {
      await api('score', { game: id, score });
      saved.textContent = score > (before ?? 0) ? 'Новый рекорд сохранён.' : `Твой рекорд: ${before ?? 0}.`;
      const best = $(`[data-game="${id}"] .game-best`);
      if (best) best.textContent = `Рекорд ${user.scores[id]}`;
    } catch (e) { saved.textContent = e.message; }
  });
}

document.addEventListener('click', (e) => {
  const t = e.target.closest('[data-threat],[data-game],[data-skip]');
  if (!t) return;
  if (t.dataset.threat) showThreat(t.dataset.threat);
  else if (t.dataset.game) playGame(t.dataset.game);
  else { e.preventDefault(); main.focus(); }
});

// ---------- Меню и переходы между вкладками ----------

const MENU = ['', 'threats', 'solutions', 'games', 'check', 'sos', 'rating'];
const links = MENU.map((k) => `<a href="#/${k}">${pages[k].title}</a>`).join('');
$('#nav').innerHTML = links;
$('#footnav').innerHTML = links;

function drawAccount() {
  $('#account').innerHTML = user ? `<a class="btn line" href="#/profile">${esc(user.name)}</a>` : '<a class="btn red" href="#/login">Войти</a>';
}

function menu(open) {
  document.body.classList.toggle('menu-open', open);
  $('#burger').setAttribute('aria-expanded', open);
  $('#burger').textContent = open ? 'Закрыть' : 'Меню';
}
$('#burger').addEventListener('click', () => menu(!document.body.classList.contains('menu-open')));
document.addEventListener('keydown', (e) => { if (e.key === 'Escape') menu(false); });
$('#nav').addEventListener('click', (e) => { if (e.target.closest('a')) menu(false); });

let turn = 0;
async function route(first) {
  const mine = ++turn;
  let key = location.hash.replace(/^#\/?/, '');
  if (!Object.hasOwn(pages, key)) key = '';
  if (key === 'login' && user) key = 'profile';
  closeDialog();
  menu(false);

  // Шторки закрывают старую страницу, потом открывают новую
  shutter.classList.add('is-shut');
  if (first !== true && !calm) await wait(430);
  if (mine !== turn) return;

  leavePage();
  leavePage = () => {};
  const page = pages[key];
  main.innerHTML = page.html();
  document.title = `${page.title} | ZeroDay`;
  $$('#nav a, #footnav a').forEach((a) => {
    if (a.getAttribute('href') === `#/${key}`) a.setAttribute('aria-current', 'page');
    else a.removeAttribute('aria-current');
  });
  scrollTo(0, 0);
  if (first !== true) main.focus({ preventScroll: true });
  const stop = page.init && page.init();
  if (typeof stop === 'function') leavePage = stop;
  await wait(60);
  if (mine === turn) shutter.classList.remove('is-shut');
}

addEventListener('hashchange', route);
drawAccount();
api('me').catch((e) => toast(e.message)).finally(() => route(true));
