'use strict';
if (typeof require === 'function') var Campaign = require('./campaign');
// The original's start menu, headless: a state, a key in, a new state out, and each screen as
// 320x200 palette indexes. Art, fonts and words arrive as data (menu/load.js).
(function () {
  const BLACK = 0;
  const INTRO = ['title', 'mountain', 'command'];
  // Colour numbers of the text: the bold font's, then the thin one's on the enrolment picture and on
  // mission control's screen.
  const COLOURS = { greyed: 8, bold: 15, outline: 0, enrol: { green: 9, red: 6 }, control: { green: 14, red: 13 } };
  const RANK_KEYS = ['F1', 'F2', 'F3', 'F4', 'F5'];
  const NAME_LENGTH = 14;

  const emptyLoad = () => ({ counts: Array(10).fill(0), stations: Array.from({ length: 7 }, () => ({ weapon: -1, count: 0 })) });

  // Adds one store to the first station, in the weapon's own order, that can take it.
  function addStore(arming, load, w) {
    const s = arming.order[w].find((at) => {
      const { weapon, count } = load.stations[at];
      return (count === 0 || weapon === w) && count < arming.max[w][at];
    });
    if (s === undefined) return load;
    const stations = load.stations.map((st, i) => (i === s ? { weapon: w, count: st.count + 1 } : st));
    return { counts: load.counts.map((n, i) => (i === w ? n + 1 : n)), stations };
  }
  // Takes one back, from the last station in that order that holds the weapon.
  function removeStore(arming, load, w) {
    const s = [...arming.order[w]].reverse().find((at) => load.stations[at].weapon === w && load.stations[at].count > 0);
    if (s === undefined) return load;
    const stations = load.stations.map((st, i) => (i !== s ? st : { weapon: st.count > 1 ? w : -1, count: st.count - 1 }));
    return { counts: load.counts.map((n, i) => (i === w ? n - 1 : n)), stations };
  }
  const weight = (arming, load) => load.counts.reduce((sum, n, w) => sum + n * arming.weights[w], 0);

  // The advanced settings: what each may be, the preset of each picture, and the ones the
  // original picture has no use for. A player's changes are kept per picture.
  const CHOICES = { resolution: ['original', 'full'], distance: ['original', 'unlimited'], shadows: [false, true], shallows: [false, true], ground: [false, true], clouds: [false, true], turn: ['12', '20', '40', '0'] };
  const ALL = { resolution: 'full', distance: 'unlimited', shadows: true, shallows: true, ground: true, clouds: true, turn: '40' };
  const PRESETS = {
    original: { ...ALL, resolution: 'original', distance: 'original', shadows: false, shallows: false, ground: false, clouds: false },
    clear: { ...ALL, shadows: false, ground: false }, // "Enhanced"
  };
  const locked = (picture, key) => picture === 'original' && ['shadows', 'shallows', 'ground', 'clouds'].includes(key);
  function settings(options, picture = options.picture) {
    const out = { ...(PRESETS[picture] || ALL) }, own = (options.advanced || {})[picture] || {};
    for (const [key, list] of Object.entries(CHOICES)) if (!locked(picture, key) && list.includes(own[key])) out[key] = own[key];
    return out;
  }
  const tune = (advanced, picture, key, value) => ({ ...advanced, [picture]: { ...advanced[picture], [key]: value } });

  const initial = () => ({
    screen: 'title', name: '', rank: 0, theatre: 0, plane: 0, load: emptyLoad(), mission: 0, note: '', progress: Campaign.empty(), last: null,
    options: { flight: 'smooth', picture: 'original', sound: 'on', advanced: {} },
  });

  const go = (state, screen, more) => ({ ...state, ...more, screen, note: '' });
  const digit = (code) => { const m = /^(Digit|Numpad)(\d)$/.exec(code); return m ? +m[2] : null; };

  // input: { code, char, ctrl }. context: { arming, campaign, pictures, theatreNames }.
  // Returns { state, fly? }.
  function press(state, input, context) {
    const { code, char, ctrl } = input, n = digit(code), to = (screen, more) => ({ state: go(state, screen, more) });
    const stay = (more) => ({ state: { ...state, note: '', ...more } });
    const back = code === 'Escape';
    switch (state.screen) {
      case 'title': return to('mountain');
      case 'mountain': return to('command');
      case 'command': { // the last pilot is there to take, else the original's own
        const name = state.name || context.defaultPilot || '';
        return to('enrol', { name, filed: name, offered: true });
      }
      case 'enrol': {
        if (RANK_KEYS.includes(code)) return stay({ rank: RANK_KEYS.indexOf(code) });
        if (back) return to('main', { name: state.name.trim() || context.defaultPilot || '' });
        if (code === 'Enter' || code === 'NumpadEnter') {
          const name = state.name.trim(); // a pilot on file needs no asking, a new one does
          return name ? to(name === state.filed ? 'fileOk' : 'confirm', { name }) : stay();
        }
        if (code === 'Backspace') return stay({ name: state.name.slice(0, -1), offered: false });
        if (char && /^[A-Za-z0-9 .']$/.test(char) && (state.offered || state.name.length < NAME_LENGTH)) return stay({ name: (state.offered || state.name === context.defaultPilot ? '' : state.name) + char.toUpperCase(), offered: false });
        return stay();
      }
      case 'confirm':
        if (code === 'KeyY') return to('main', { name: state.name.trim() });
        return code === 'KeyN' || back ? to('enrol', { name: state.filed, offered: true }) : stay();
      case 'fileOk': return to('main');
      case 'main':
        if (back) return to('title');
        if (code === 'KeyO') return to('options');
        if (n === 1) return to('enrol', { filed: state.name, offered: true });
        if (n === 2) return to('theatre');
        if (n === 3) return to('plane');
        if (n === 4) return to('arm');
        if (n === 5) return to('top');
        if (n === 6) return { state: go(state, 'main'), fly: { theatre: state.theatre, group: 0, start: 'air', stores: null } };
        if (n === 7) return to('control');
        if (n === 8) return stay({ note: 'TWO PLAYERS: NOT IN THIS PORT' });
        return stay();
      case 'theatre':
        if (n >= 1 && n <= 4) return to('main', { theatre: n - 1, mission: 0 });
        return back ? to('main') : stay();
      case 'plane':
        if (n === 1 || n === 2) return to('main', { plane: n - 1 });
        return back ? to('main') : stay();
      case 'arm': {
        if (back || code === 'Enter' || code === 'NumpadEnter') return to('main');
        if (n === null) return stay();
        const w = (n + 9) % 10; // 1..9, then 0
        return stay({ load: (ctrl || input.remove ? removeStore : addStore)(context.arming, state.load, w) });
      }
      case 'top': return to('main');
      case 'control':
        if (n === 1) return to('missions');
        if (n === 4) return to('log');
        if (n === 2 || n === 3) return stay({ note: 'NOT IN THIS PORT YET' });
        if (n === 5 || back) return to('main');
        if (n === 6 && state.mission) return to('briefing');
        return stay();
      case 'missions': {
        const chosen = n === 0 ? 10 : n;
        const id = chosen && Campaign.offered(context.campaign, state.theatre, state.progress, state.rank)[chosen - 1];
        if (id) return to('control', { mission: id });
        return back ? to('control') : stay();
      }
      case 'briefing':
        if (back) return to('control');
        // A mission's ground units are the group of its place among the theatre's numbers.
        return { state: go(state, 'control'), fly: { theatre: state.theatre, group: state.mission - context.campaign.theatres[state.theatre].first, mission: state.mission, start: 'runway', stores: state.load.counts.slice(0, 9) } };
      case 'options': {
        const next = (value, list) => list[(list.indexOf(value) + 1) % list.length];
        const set = (key, list) => stay({ options: { ...state.options, [key]: next(state.options[key], list) } });
        if (n === 1) return set('flight', ['smooth', 'original']);
        if (n === 2) return set('picture', context.pictures.map((p) => p.id));
        if (n === 3) return set('sound', ['on', 'off']);
        if (n === 4) return to('advanced');
        return back ? to('main') : stay();
      }
      case 'advanced': {
        const { picture, advanced, flight } = state.options, key = Object.keys(CHOICES)[n - 1];
        if (key && !locked(picture, key) && !(key === 'turn' && flight === 'original')) {
          const list = CHOICES[key], value = list[(list.indexOf(settings(state.options)[key]) + 1) % list.length];
          return stay({ options: { ...state.options, advanced: tune(advanced, picture, key, value) } });
        }
        if (n === 8) {
          const rest = { ...advanced };
          delete rest[picture];
          return stay({ options: { ...state.options, advanced: rest } });
        }
        return back ? to('options') : stay();
      }
      case 'log': return to('control');
      case 'debrief': return to('control');
      default: return to('main');
    }
  }

  // A mission flown: result { success, ending ('landed' | 'crashed' | 'ejected'), score, kills }.
  function debrief(state, result, context) {
    const progress = Campaign.record(context.campaign, state.progress, { theatre: state.theatre, id: state.mission, ...result });
    const won = progress.awards.filter((n) => !state.progress.awards.includes(n));
    return go(state, 'debrief', { progress, last: { ...result, won }, mission: Campaign.counted(result) ? 0 : state.mission });
  }

  // ---- drawing ---------------------------------------------------------------
  function put(px, x, y, c) { if (x >= 0 && x < 320 && y >= 0 && y < 200) px[y * 320 + x] = c; }
  function sprite(px, s, x, y, clear) {
    for (let j = 0; j < s.h; j++) for (let i = 0; i < s.w; i++) if (s.px[j * s.w + i] !== clear) put(px, x + i, y + j, s.px[j * s.w + i]);
  }
  // The bold font: fixed 8 pixels; of each pair the first byte is the black edge, the second the letter.
  function bold(px, menu, text, x, y, letter = COLOURS.bold) {
    [...text].forEach((ch, n) => {
      const g = menu.fonts.bold[ch];
      if (!g || ch === ' ') return;
      for (let r = 0; r < 10; r++) for (let i = 0; i < 8; i++) {
        const bit = 128 >> i;
        if (g[2 * r + 1] & bit) put(px, x + 8 * n + i, y + r, letter);
        else if (g[2 * r] & bit) put(px, x + 8 * n + i, y + r, COLOURS.outline);
      }
    });
  }
  // The thin font is as wide as each letter.
  const widthOf = (g) => {
    if (!g) return 4;
    let used = 0;
    for (const b of g) used |= b;
    let w = 8;
    while (w > 1 && !(used & (1 << (8 - w)))) w--;
    return w;
  };
  const thinWidth = (menu, text) => [...text].reduce((sum, ch) => sum + widthOf(menu.fonts.thin[ch]) + 1, -1);
  function thin(px, menu, text, x, y, colour) {
    for (const ch of text) {
      const g = menu.fonts.thin[ch];
      if (g) for (let r = 0; r < 5; r++) for (let i = 0; i < 8; i++) if ((g[2 * r] | g[2 * r + 1]) & (128 >> i)) put(px, x + i, y + r, colour);
      x += widthOf(g) + 1;
    }
  }
  const centred = (px, menu, text, y, colour) => thin(px, menu, text, 160 - (thinWidth(menu, text) >> 1), y, colour);
  const block = (px, x, y, c) => { for (let j = 0; j < 5; j++) for (let i = 0; i < 3; i++) put(px, x + i, y + j, c); };

  const PICTURE_OF = { title: 'title', mountain: 'mountain', command: 'command', enrol: 'enrol', confirm: 'enrol', fileOk: 'enrol', control: null, missions: null, log: null, debrief: null };

  // -> { pixels, palette, back (the plain picture under it, or null), file, spots: [{x, y, w, h, key}] }
  function draw(state, menu, context) {
    const name = state.screen === 'briefing' ? `base${state.theatre}` : state.screen in PICTURE_OF ? PICTURE_OF[state.screen] : 'sky';
    const picture = name && menu.pictures[name];
    const ink = ['enrol', 'confirm', 'fileOk'].includes(state.screen) ? COLOURS.enrol : COLOURS.control;
    const px = picture ? Uint8Array.from(picture.px) : new Uint8Array(320 * 200).fill(BLACK);
    const out = { pixels: px, palette: picture ? picture.palette : menu.control, back: picture ? picture.px : null, file: picture ? picture.file : null, spots: [] };
    const w = menu.words, spot = (x, y, width, height, code, more) => out.spots.push({ x, y, w: width, h: height, key: { code, ...more } });
    const item = (text, x, y, code) => { bold(px, menu, text, x, y); spot(x, y, 8 * text.length, 11, code); };
    const thinItem = (text, x, y, code) => { thin(px, menu, text, x, y, ink.green); spot(x, y - 2, thinWidth(menu, text), 9, code); };
    const pilot = () => {
      block(px, 86, 174, ink.green); block(px, 86, 182, ink.green);
      thin(px, menu, `${w.ranks[state.rank]}   ${state.name}`, 92, 174, ink.green);
      thin(px, menu, w.group, 92, 182, ink.green);
    };
    const screenFrame = () => { for (const [x, y, s] of menu.frame) sprite(px, s, x, y, -1); };
    const anywhere = () => spot(0, 0, 320, 200, 'Space');

    if (INTRO.includes(state.screen) || state.screen === 'briefing') anywhere();
    else if (['enrol', 'confirm', 'fileOk'].includes(state.screen)) {
      const shown = `${state.name}${state.screen === 'enrol' ? '_' : ''}`;
      thin(px, menu, ':', 168, 128, ink.green);
      thin(px, menu, shown, 172, 128, ink.green);
      block(px, 86, 141 + 8 * state.rank, ink.red);
      RANK_KEYS.forEach((key, i) => spot(91, 140 + 8 * i, 60, 8, key));
      if (state.screen === 'confirm') {
        thin(px, menu, w.enrolAsk, 175, 141, ink.green);
        thin(px, menu, w.yesNo, 175, 149, ink.green);
        spot(175, 139, 60, 9, 'KeyY'); spot(175, 149, 60, 9, 'KeyN');
      } else if (state.screen === 'fileOk') {
        w.fileOk.forEach((text, i) => thin(px, menu, text, 175, 141 + 8 * i, ink.green));
        anywhere();
      } else spot(91, 126, 200, 10, 'Enter');
    } else if (state.screen === 'main') {
      bold(px, menu, w.title, 120, 24);
      w.main.forEach((text, i) => item(text, 64, 56 + 14 * i, i < 8 ? `Digit${i + 1}` : 'Escape'));
      item('O: OPTIONS', 64, 182, 'KeyO');
      if (state.note) bold(px, menu, state.note, 160 - 4 * state.note.length, 40);
    } else if (state.screen === 'theatre') {
      bold(px, menu, w.theatreTitle, 64, 24);
      w.theatres.forEach((text, i) => item(text, 64, 56 + 14 * i, `Digit${i + 1}`));
    } else if (state.screen === 'plane') {
      for (const [x, y, s] of menu.planes.flat()) sprite(px, s, x, y, -1);
      bold(px, menu, w.planeTitle, 96, 16);
      item(w.planes[0], 80, 176, 'Digit1');
      item(w.planes[1], 200, 176, 'Digit2');
      spot(8, 2, 144, 170, 'Digit1'); spot(192, 40, 120, 130, 'Digit2');
    } else if (state.screen === 'arm') {
      for (const [x, y, s] of menu.planes[state.plane]) sprite(px, s, x, y, -1);
      const left = state.plane ? 8 : 144;
      for (let i = 0; i < 10; i++) {
        const x = left + (i < 5 ? 0 : 88), y = 15 + 30 * (i % 5);
        bold(px, menu, `${(i + 1) % 10}:`, x, y);
        sprite(px, menu.icons[i], x + 16, y - 9, 3);
        bold(px, menu, w.weapons[i], x + 32, y - 6);
        bold(px, menu, String(state.load.counts[i]).padStart(2, '0'), x + 32, y + 5);
        spot(x, y - 9, 80, 28, `Digit${(i + 1) % 10}`);
      }
      const x = state.plane ? 8 : 80;
      w.armHelp.forEach((text, i) => bold(px, menu, text, x, 160 + 12 * i));
      spot(x, 184, 130, 11, 'Enter');
      const gauge = state.plane ? 160 : 256;
      bold(px, menu, `${String(weight(menu.arming, state.load)).padStart(5, '0')}LB`, gauge, 160);
      sprite(px, menu.loadBar, gauge, 172, 3);
      bold(px, menu, state.load.stations.map((s) => s.count).join(''), gauge, 184);
    } else if (state.screen === 'top') {
      bold(px, menu, w.topTitle, 80, 18);
      const table = [...menu.pilots, ...(state.progress.score ? [{ name: state.name, score: state.progress.score, rank: state.rank, fate: 0 }] : [])].sort((a, b) => b.score - a.score).slice(0, 10);
      table.forEach((p, i) => {
        const y = 44 + 15 * i, rank = w.ranks[p.rank] || '';
        bold(px, menu, rank, 64 - 8 * rank.length, y);
        bold(px, menu, p.name.slice(0, NAME_LENGTH), 72, y);
        bold(px, menu, String(p.score).padStart(6, '0'), 192, y);
        bold(px, menu, w.fates[p.fate] || '', 248, y);
      });
      anywhere();
    } else if (state.screen === 'control') {
      screenFrame();
      centred(px, menu, w.control, 35, ink.red);
      const items = w.controlItems.map((text, i) => [`${i + 1}:`, text]);
      if (state.mission) items.push(['6:', `${w.accept} ${context.campaign.missions[state.mission].name}`]);
      items.forEach(([key, text], i) => { thin(px, menu, key, 87, 66 + 12 * i, ink.green); thinItem(text, 105, 66 + 12 * i, `Digit${i + 1}`); });
      if (state.note) centred(px, menu, state.note, 150, ink.red);
      pilot();
    } else if (state.screen === 'missions') {
      screenFrame();
      centred(px, menu, context.theatreNames[state.theatre].toUpperCase(), 24, ink.red);
      centred(px, menu, w.chooseMission, 36, ink.red);
      Campaign.offered(context.campaign, state.theatre, state.progress, state.rank).forEach((id, k) => {
        thin(px, menu, `${w.mission} ${k + 1}:`, 87, 58 + 10 * k, ink.green);
        thinItem(context.campaign.missions[id].name, 160, 58 + 10 * k, `Digit${(k + 1) % 10}`);
      });
      pilot();
    } else if (state.screen === 'log') {
      screenFrame();
      const [title, awards, completed, migs, score, name, rank] = w.log, p = state.progress;
      centred(px, menu, title, 26, ink.red);
      [[name, state.name], [rank, w.ranks[state.rank]], [completed, p.completed], [migs, p.kills], [score, p.score]]
        .forEach(([label, value], i) => { thin(px, menu, label, 153 - thinWidth(menu, label), 48 + 9 * i, ink.green); thin(px, menu, String(value), 163, 48 + 9 * i, ink.green); });
      centred(px, menu, awards, 100, ink.red);
      p.awards.forEach((n, i) => centred(px, menu, w.medals[n], 112 + 9 * i, ink.green));
      pilot();
      anywhere();
    } else if (state.screen === 'debrief') {
      screenFrame();
      const r = state.last;
      thin(px, menu, w.outcomeTitle, 16, 23, ink.red);
      const said = !r.success ? [w.notDone, ...(r.ending === 'landed' ? [] : [r.ending === 'ejected' ? w.ejected : w.crashed])]
        : r.ending === 'landed' ? [w.done] : r.ending === 'ejected' ? w.doneEject : [w.doneCrash];
      said.forEach((line, i) => thin(px, menu, line, 16, 32 + 10 * i, ink.green));
      thin(px, menu, w.score, 16, 86, ink.red);
      thin(px, menu, String(r.score), 74, 86, ink.green);
      thin(px, menu, w.awards, 16, 104, ink.red);
      r.won.forEach((n, i) => thin(px, menu, w.medals[n], 16, 116 + 9 * i, ink.green));
      pilot();
      anywhere();
    } else if (state.screen === 'options' || state.screen === 'advanced') {
      const o = state.options, chosen = context.pictures.find((p) => p.id === o.picture) || context.pictures[0];
      let lines;
      if (state.screen === 'options') {
        bold(px, menu, 'OPTIONS', 132, 24);
        lines = [`FLIGHT: ${o.flight}`, `PICTURE: ${chosen.name}`, `SOUND: ${o.sound} (NOT YET)`, 'ADVANCED...'].map((text) => ({ text }));
      } else {
        const title = `ADVANCED: ${chosen.name}`.toUpperCase().slice(0, 37), now = settings(o), onOff = (v) => (v ? 'on' : 'off');
        bold(px, menu, title, 160 - 4 * title.length, 24);
        const speed = o.flight === 'original' ? '0' : now.turn;
        lines = [
          `RESOLUTION: ${now.resolution === 'original' ? '320x200' : 'full'}`, `DRAW DISTANCE: ${now.distance}`,
          `SOFT SHADOWS: ${onOff(now.shadows)}`, `SOFT SHALLOWS: ${onOff(now.shallows)}`, `SOFT GROUND: ${onOff(now.ground)}`, `SOFT CLOUDS: ${onOff(now.clouds)}`,
          `TURN SPEED: ${{ 12: 'slow PC', 20: 'mid', 40: 'fast PC', 0: 'original' }[speed]}`, 'RESET TO PRESET',
        ].map((text, i) => { const key = Object.keys(CHOICES)[i]; return { text, grey: !!key && (locked(o.picture, key) || (key === 'turn' && o.flight === 'original')) }; });
      }
      [...lines, { text: 'BACK', esc: true }].forEach(({ text, grey, esc }, i) => {
        const line = `${esc ? 'ESC' : i + 1}: ${text}`.toUpperCase().slice(0, 37), y = 44 + 13 * i;
        if (grey) bold(px, menu, line, 16, y, COLOURS.greyed);
        else item(line, 16, y, esc ? 'Escape' : `Digit${i + 1}`);
      });
    }
    return out;
  }

  // ---- what is kept between visits -------------------------------------------
  // Anything stored may be old or damaged: only what checks out is taken.
  function restore(text, context) {
    const state = initial();
    const within = (v, n) => Number.isInteger(v) && v >= 0 && v < n;
    const stock = (counts) => counts.slice(0, 10).reduce((load, n, w) => {
      for (let i = 0; within(n, 22) && i < n; i++) load = addStore(context.arming, load, w);
      return load;
    }, emptyLoad());
    // From [weapon, count] per station. Which station holds what cannot be told from the counts alone.
    const placed = (list) => {
      if (!Array.isArray(list) || list.length !== 7) return null;
      const load = emptyLoad();
      for (const [at, entry] of list.entries()) {
        const [w, n] = Array.isArray(entry) ? entry : [];
        if (w === -1) continue;
        if (!within(w, 10) || !within(n, 1 + context.arming.max[w][at]) || n === 0) return null;
        load.stations[at] = { weapon: w, count: n };
        load.counts[w] += n;
      }
      return load;
    };
    state.load = placed(context.firstStations) || state.load; // as the original's own log has it
    let saved;
    try { saved = JSON.parse(text); } catch { return state; }
    if (!saved || typeof saved !== 'object' || saved.version !== 1) return state;
    if (typeof saved.name === 'string') state.name = saved.name.replace(/[^A-Z0-9 .']/g, '').slice(0, NAME_LENGTH);
    if (within(saved.rank, 5)) state.rank = saved.rank;
    if (within(saved.theatre, 4)) state.theatre = saved.theatre;
    if (within(saved.plane, 2)) state.plane = saved.plane;
    state.load = placed(saved.stations) || (Array.isArray(saved.counts) ? stock(saved.counts) : state.load);
    state.progress = Campaign.check(saved.progress);
    const o = saved.options || {};
    if (['smooth', 'original'].includes(o.flight)) state.options.flight = o.flight;
    if (['on', 'off'].includes(o.sound)) state.options.sound = o.sound;
    for (const { id } of context.pictures) {
      for (const [key, list] of Object.entries(CHOICES)) {
        const value = o.advanced?.[id]?.[key];
        if (list.includes(value)) state.options.advanced = tune(state.options.advanced, id, key, value);
      }
    }
    if (context.pictures.some((p) => p.id === o.picture)) state.options.picture = o.picture;
    return state;
  }
  const save = (s) => JSON.stringify({ version: 1, name: s.name, rank: s.rank, theatre: s.theatre, plane: s.plane, stations: s.load.stations.map((st) => [st.weapon, st.count]), options: s.options, progress: s.progress });

  const Menu = { initial, press, debrief, settings, draw, addStore, removeStore, emptyLoad, weight, restore, save };
  if (typeof module !== 'undefined') module.exports = Menu;
  else globalThis.Menu = Menu;
})();
