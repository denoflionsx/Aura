'use strict';
// The admin panel's page (panel.rs serves it). Everything a player can choose (names above all) goes
// in as text, never as markup.

const $ = (id) => document.getElementById(id);
const SVG = 'http://www.w3.org/2000/svg';

function fill(el, props, kids) {
  for (const [k, v] of Object.entries(props || {})) {
    if (v === undefined || v === null || v === false) continue;
    if (k.startsWith('on')) el.addEventListener(k.slice(2), v);
    else el.setAttribute(k, v === true ? '' : v);
  }
  for (const c of kids.flat(Infinity)) if (c !== null && c !== undefined && c !== false) el.append(c);
  return el;
}
const h = (tag, props, ...kids) => fill(document.createElement(tag), props, kids);
const s = (tag, props, ...kids) => fill(document.createElementNS(SVG, tag), props, kids);

// ---- The server ----

const DOOR = ['login', 'invite', 'setup']; // (asked without being signed in: a 401 is their own answer)
async function api(path, body) {
  const r = await fetch('api/' + path, body === undefined ? {} : {
    method: 'POST', headers: { 'Content-Type': 'application/json', 'X-Aura-Panel': '1' }, body: JSON.stringify(body),
  });
  const v = await r.json().catch(() => ({}));
  if (r.status === 401 && !DOOR.includes(path)) { showLogin(); throw new Error('Sign in first.'); }
  if (!r.ok) throw new Error(v.error || 'The server answered ' + r.status + '.');
  return v;
}

let toastTimer;
function toast(text) {
  $('toast').textContent = text;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => { $('toast').textContent = ''; }, 7000);
}

// ---- Words ----

const pad = (n) => String(n).padStart(2, '0');
function when(secs) {
  if (!secs) return 'never';
  const d = new Date(secs * 1000);
  return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())} ${pad(d.getHours())}:${pad(d.getMinutes())}`;
}
function stamp(t) { // a backup's folder or a report's line, UTC
  const m = /^(\d{4})(\d\d)(\d\d)-(\d\d)(\d\d)(\d\d)$/.exec(t);
  return m ? when(Date.UTC(+m[1], m[2] - 1, +m[3], +m[4], +m[5], +m[6]) / 1000) : t;
}
function lasted(secs) {
  const d = Math.floor(secs / 86400), hr = Math.floor(secs / 3600) % 24, m = Math.floor(secs / 60) % 60;
  return d ? `${d} d ${hr} h` : hr ? `${hr} h ${m} min` : `${m} min`;
}
const count = (n, one, many) => `${n} ${n === 1 ? one : many || one + 's'}`;
const ROLES = { player: 'Player', moderator: 'Moderator', gm: 'Game master', admin: 'Admin' };
const roleTag = (r) => r && r !== 'player' && ROLES[r] ? h('span', { class: 'tag staff' }, ROLES[r]) : null;
const heading = (p) => p.name + (p.floor ? `, floor B${p.floor}` : '');
const KINDS = { field: 'Field', dungeon: 'Dungeon', boss: 'Boss fight', 'event field': 'Story field', 'event dungeon': 'Story dungeon' };

// ---- Dialogs: ask({title, text, fields, ok, danger}) gives the fields' values, or null ----

function ask({ title, text, fields = [], ok = 'OK', danger, cancel = 'Cancel', extra }) {
  return new Promise((done) => {
    const d = $('dialog');
    const inputs = {};
    const rows = fields.map((f) => {
      const el = f.options
        ? h('select', { name: f.name }, f.options.map(([v, t]) => h('option', { value: v, selected: v === f.value }, t)))
        : h('input', { name: f.name, type: f.type || 'text', value: f.value, required: f.required, min: f.min, max: f.max, maxlength: f.most, list: f.list, autocomplete: 'off' });
      inputs[f.name] = el;
      return h('label', {}, f.label, el);
    });
    let answer = null;
    const form = h('form', { method: 'dialog', onsubmit: (e) => {
      e.preventDefault();
      answer = Object.fromEntries(Object.entries(inputs).map(([k, el]) => [k, el.value.trim()]));
      d.close();
    } },
      h('h2', {}, title), text && h('p', {}, text), extra, rows,
      h('div', { class: 'actions' },
        cancel && h('button', { type: 'button', onclick: () => d.close() }, cancel),
        h('button', { class: danger ? 'danger' : 'primary' }, ok)));
    d.replaceChildren(form);
    d.onclose = () => done(answer);
    d.showModal();
  });
}

/// Does something, says how it went, and shows the page (or `then`'s) as it is after.
async function act(body, ...then) {
  try {
    const v = await api('do', body);
    toast(v.said || 'Done.');
    if (then.length) go(...then); else await refresh(true);
    return v;
  } catch (e) { toast(e.message); return null; }
}

const TIMES = [['30m', '30 minutes'], ['2h', '2 hours'], ['1d', '1 day'], ['7d', '7 days'], ['30d', '30 days'], ['forever', 'Until it’s lifted']];
const WHY = { name: 'why', label: 'Reason (the player sees it)', most: 60 };

async function kick(name, who) {
  const a = await ask({ title: `Kick ${name}?`, text: 'They can join again.', fields: [WHY], ok: 'Kick', danger: true });
  if (a) act({ op: 'kick', ...who, ...a });
}
async function warn(name, id) {
  const a = await ask({ title: `Warn ${name}`, fields: [{ name: 'text', label: 'Message', required: true, most: 45 }], ok: 'Send' });
  if (a) act({ op: 'warn', id, ...a });
}
async function give(name, id, slot, on) {
  const all = await items().catch((e) => { toast(e.message); return null; });
  if (!all) return;
  const a = await ask({ title: `Give ${name} an item`, text: on ? 'Their bag needs room: an item that doesn’t fit is lost.' : 'They aren’t playing. The item waits, and they get it the next time they enter The World.', fields: [
    { name: 'item', label: 'Item', list: 'item-list', required: true }, { name: 'count', label: 'How many', type: 'number', min: 1, max: 99, value: 1, required: true }], ok: 'Give' });
  if (!a) return;
  const want = a.item.toLowerCase();
  const found = all.filter((i) => itemText(i).toLowerCase() === want || i.code.toLowerCase() === want || i.name.toLowerCase() === want);
  if (found.length !== 1) return toast(found.length ? `${a.item} is several items: choose one with its code.` : `No item ${a.item}.`);
  act({ op: 'give', id, slot, category: found[0].category, item: found[0].id, count: +a.count });
}

let itemsKnown;
const itemText = (i) => i.code ? `${i.name} (${i.code})` : i.name;
async function items() {
  if (!itemsKnown) {
    itemsKnown = (await api('items')).items;
    $('item-list').replaceChildren(...itemsKnown.map((i) => h('option', { value: itemText(i) })));
  }
  return itemsKnown;
}

// ---- Pages ----

let live = null, drawn = '';
const TABS = [['players', 'Players'], ['places', 'Fields and dungeons'], ['accounts', 'Accounts'], ['reports', 'Reports'], ['deleted', 'Deleted characters'], ['record', 'Staff record']];
const route = () => {
  const r = location.hash.slice(1).split('/').map((p) => { try { return decodeURIComponent(p); } catch { return ''; } });
  return LIVE[r[0]] || READ[r[0]] ? r : ['players'];
};
const go = (...parts) => { location.hash = parts.map(encodeURIComponent).join('/'); };
const link = (text, ...parts) => h('button', { class: 'link', type: 'button', 'data-k': 'go ' + parts.join('/'), onclick: () => go(...parts) }, text);
const back = (text, ...parts) => h('p', { class: 'back' }, link('← ' + text, ...parts));
const table = (heads, rows) => h('div', { class: 'scroll' }, h('table', {},
  h('thead', {}, h('tr', {}, heads.map((t) => h('th', { scope: 'col', class: t.startsWith('#') ? 'num' : null }, t.replace('#', ''))))), h('tbody', {}, rows)));

function players() {
  const l = live.players;
  if (!l.length) return h('p', { class: 'empty' }, 'Nobody is online.');
  return table(['Player', '#Level', 'Where', 'Party', '#Ping', ''], l.map((p) => h('tr', {},
    h('td', {}, p.id && p.slot ? link(p.name, 'character', p.id, p.slot) : p.name, roleTag(p.role)),
    h('td', { class: 'num' }, p.level ?? ''),
    h('td', {}, p.place_id ? link(p.place, 'place', p.place_id) : p.place),
    h('td', {}, p.party ? `${p.party}’s` : ''),
    h('td', { class: 'num' }, p.ping === null ? '' : `${p.ping} ms`),
    h('td', {}, h('div', { class: 'row-actions' },
      p.id && h('button', { 'data-k': 'account ' + p.peer, onclick: () => go('account', p.id) }, 'Account'),
      h('button', { class: 'danger', 'data-k': 'kick ' + p.peer, onclick: () => kick(p.name, p.id ? { id: p.id } : { peer: p.peer }) }, 'Kick'))))));
}

function places() {
  const l = [...live.places].sort((a, b) => b.players.length - a.players.length || a.name.localeCompare(b.name) || (a.floor || 0) - (b.floor || 0));
  return [
    l.length ? table(['Place', 'Kind', 'Server', 'Players', '#Enemies', '#Boxes'], l.map((p) => h('tr', {},
      h('td', {}, link(heading(p), 'place', p.id)),
      h('td', {}, KINDS[p.kind] || p.kind, p.owner && h('div', { class: 'soft' }, `${p.owner}’s copy`)),
      h('td', {}, p.server),
      h('td', {}, p.players.join(', ') || h('span', { class: 'soft' }, `Empty for ${p.empty} s`)),
      h('td', { class: 'num' }, p.enemies),
      h('td', { class: 'num' }, p.boxes))))
      : h('p', { class: 'empty' }, 'No field or dungeon is open. One opens when a player goes in, and closes a minute after the last one leaves.'),
    h('h3', {}, 'Towns'),
    live.towns.length ? table(['Town', 'Server', '#Channel', '#Players'], live.towns.map((t) => h('tr', {},
      h('td', {}, t.name), h('td', {}, t.server), h('td', { class: 'num' }, t.channel), h('td', { class: 'num' }, t.players))))
      : h('p', { class: 'soft' }, 'Nobody is in a town.'),
  ];
}

const MARKS = {
  player: (x, y, r, c) => s('circle', { cx: x, cy: y, r, class: c || 'player' }),
  ai: (x, y, r) => s('circle', { cx: x, cy: y, r: r * .7, class: 'ai' }),
  enemy: (x, y, r) => s('path', { d: `M${x} ${y - r}L${x + r} ${y + r * .8}H${x - r}Z`, class: 'enemy' }),
  boss: (x, y, r) => s('circle', { cx: x, cy: y, r: r * 2, class: 'boss', 'stroke-width': r * .5 }),
  box: (x, y, r) => s('rect', { x: x - r * .8, y: y - r * .8, width: r * 1.6, height: r * 1.6, class: 'box' }),
  portal: (x, y, r, c) => s('circle', { cx: x, cy: y, r: r * .9, class: c || 'portal', 'stroke-width': r * .3 }),
};

/// Players standing together share one label.
function names(all, near) {
  const out = [];
  for (const [x, y, n] of all) {
    const by = out.find((o) => Math.hypot(o[0] - x, o[1] - y) < near);
    if (by) by[2] += ', ' + n; else out.push([x, y, n]);
  }
  return out;
}

/// Where everything in a place is. A field wraps at its edges, so each thing is put in one copy of it.
function map(p) {
  const [w, t] = p.wrap, wraps = w > 0 && t > 0;
  const at = (o) => wraps ? [((o.x % w) + w) % w, ((o.y % t) + t) % t] : [o.x, o.y];
  const all = [...p.portals, ...p.drops, ...p.monsters, ...p.there, ...(p.boss ? [p.boss] : [])].map(at);
  if (!all.length) return null;
  let [x0, y0, x1, y1] = wraps ? [0, 0, w, t] : [0, 1].map((i) => Math.min(...all.map((a) => a[i]))).concat([0, 1].map((i) => Math.max(...all.map((a) => a[i]))));
  const edge = wraps ? 0 : Math.max(x1 - x0, y1 - y0, 2000) * .1;
  x0 -= edge; y0 -= edge; x1 += edge; y1 += edge;
  const r = Math.max(x1 - x0, y1 - y0) / 110;
  // (the game's y goes up, a picture's down)
  const put = (o, kind, title, c) => {
    const [x, y] = at(o), m = MARKS[kind](x - x0, y1 - y, r, c);
    m.append(s('title', {}, title));
    return m;
  };
  return [
    s('svg', { class: 'map', viewBox: `0 0 ${x1 - x0} ${y1 - y0}`, role: 'img', 'aria-label': 'Map of the place: the lists say the same' },
      p.portals.map((o) => put(o, 'portal', (o.portal ? 'Magic portal' : 'Enemy group') + (o.used ? ', opened' : ''), o.used ? 'portal used' : 'portal')),
      p.drops.map((o) => put(o, 'box', (o.risky ? 'Risky Treasure' : 'Treasure') + (o.item ? `: ${o.item}` : ''))),
      p.monsters.map((o) => put(o, 'enemy', `${o.name}, HP ${o.hp} of ${o.max_hp}`)),
      p.boss && put(p.boss, 'boss', p.boss.name),
      p.there.map((o) => put(o, o.ai ? 'ai' : 'player', o.ai ? `${o.name}’s party member` : o.name)),
      names(p.there.filter((o) => !o.ai).map((o) => [...at(o), o.name || '']), r * 3).map(([x, y, n]) => {
        const left = x - x0 > (x1 - x0) / 2; // (written into the map, not off its edge)
        return s('text', { x: x - x0 + r * (left ? -1.5 : 1.5), y: y1 - y + r * .6, 'text-anchor': left ? 'end' : 'start', 'font-size': r * 2.4, 'stroke-width': r * .5 }, n);
      })),
    h('ul', { class: 'legend' }, [['player', 'Player'], ['ai', 'AI party member'], ['enemy', 'Enemy'], ['box', 'Box'], ['portal', 'Portal or enemy group']].map(([k, text]) =>
      h('li', {}, s('svg', { viewBox: '0 0 12 12', 'aria-hidden': 'true' }, MARKS[k](6, 6, 5)), text))),
  ];
}

function place() {
  const p = live.place;
  if (!p) return [back('Fields and dungeons', 'places'), h('p', { class: 'empty' }, 'This place has closed.')];
  const hp = (o) => `${o.hp} of ${o.max_hp}`;
  return [
    back('Fields and dungeons', 'places'),
    h('h2', {}, heading(p)),
    h('p', { class: 'soft' }, [KINDS[p.kind] || p.kind, `${p.server} server`, p.level && `level ${p.level}`, p.owner && `${p.owner}’s copy`, p.empty !== null && `empty for ${p.empty} s`].filter(Boolean).join(' · ')),
    h('div', { class: 'columns' },
      h('div', {}, h('h3', {}, 'Map'), map(p) || h('p', { class: 'soft' }, 'Nothing is here.')),
      h('div', {},
        p.boss && [h('h3', {}, 'Boss'), h('p', {}, `${p.boss.name}, HP ${hp(p.boss)}`)],
        h('h3', {}, 'Players'),
        p.there.length ? table(['Name', '#Level', '#HP', '#SP'], p.there.map((o) => h('tr', {},
          h('td', {}, o.ai ? h('span', { class: 'soft' }, `${o.name}’s party member`) : o.name, o.quiet && h('span', { class: 'tag bad' }, 'Not responding')),
          h('td', { class: 'num' }, o.level), h('td', { class: 'num' }, hp(o)), h('td', { class: 'num' }, o.ai ? '' : `${o.sp} of ${o.max_sp}`))))
          : h('p', { class: 'soft' }, 'Nobody is here.'),
        h('h3', {}, 'Enemies'),
        Object.keys(p.kinds).length ? table(['Enemy', '#Alive'], Object.entries(p.kinds).map(([n, c]) => h('tr', {}, h('td', {}, n), h('td', { class: 'num' }, c)))) : h('p', { class: 'soft' }, 'None are out now.'),
        p.drops.length ? [h('h3', {}, 'Unopened boxes'), table(['Box', 'Holds'], p.drops.map((d) => h('tr', {}, h('td', {}, d.risky ? 'Risky Treasure' : 'Treasure'), h('td', {}, d.item || 'Decided when it’s opened'))))] : null)),
  ];
}

// The accounts: read when asked for, not every two seconds.
const search = { find: '', show: 'characters', page: 0 };
const online = (id, slot) => live && live.players.some((p) => p.id === id && (slot === undefined || p.slot === slot));
const onTag = (yes) => yes ? h('span', { class: 'tag good' }, 'Online') : null;

async function accounts() {
  const v = await api(`accounts?find=${encodeURIComponent(search.find)}&show=${search.show}&page=${search.page}`);
  const turn = (by) => () => { search.page += by; refresh(true); };
  let wait;
  const again = (ms) => { clearTimeout(wait); wait = setTimeout(() => { search.page = 0; refresh(true); }, ms); };
  const last = Math.max(0, Math.ceil(v.total / v.size) - 1);
  return [
    h('div', { class: 'bar' },
      h('input', { type: 'search', 'data-k': 'find', placeholder: 'Character name or account', 'aria-label': 'Find accounts', value: search.find, oninput: (e) => { search.find = e.target.value; again(250); } }),
      h('select', { 'data-k': 'show', 'aria-label': 'Which accounts', onchange: (e) => { search.show = e.target.value; again(0); } },
        [['characters', 'With characters'], ['all', 'All accounts'], ['staff', 'Staff'], ['banned', 'Banned'], ['muted', 'Muted']].map(([k, t]) => h('option', { value: k, selected: k === search.show }, t))),
      h('span', { class: 'soft' }, count(v.total, 'account'))),
    v.accounts.length ? table(['Account', 'Characters', '#Devices', 'Last seen'], v.accounts.map((a) => h('tr', {},
      h('td', {}, h('span', { class: 'mono' }, link(a.account, 'account', a.id)), roleTag(a.role), a.banned && h('span', { class: 'tag bad' }, 'Banned'), a.muted && h('span', { class: 'tag bad' }, 'Muted'), onTag(online(a.id))),
      h('td', {}, a.characters.length ? a.characters.map((c) => h('div', {}, link(c.name, 'character', a.id, c.slot), h('span', { class: 'soft' }, ` level ${c.level} ${c.class}`))) : h('span', { class: 'soft' }, 'None')),
      h('td', { class: 'num' }, a.devices), h('td', {}, when(a.seen))))) : h('p', { class: 'empty' }, 'No accounts match.'),
    last > 0 && h('div', { class: 'bar' }, h('button', { disabled: search.page === 0, onclick: turn(-1) }, 'Newer'), `Page ${search.page + 1} of ${last + 1}`, h('button', { disabled: search.page >= last, onclick: turn(1) }, 'Older')),
  ];
}

async function account(id) {
  const a = await api('account?id=' + encodeURIComponent(id));
  const names = a.slots.filter(Boolean), name = names.length ? names[0].name : `account ${a.account}`, on = online(id);
  const penalize = (op, title, text, time) => async () => {
    const v = await ask({ title, text, fields: [{ name: 'time', label: 'For how long', options: TIMES, value: time }, WHY], ok: op === 'ban' ? 'Ban' : 'Mute', danger: true });
    if (v) act({ op, id, ...v });
  };
  return [
    back('Accounts', 'accounts'),
    h('h2', {}, `Account ${a.account}`, roleTag(a.role), onTag(on)),
    a.ban && h('p', { class: 'error' }, `Banned ${a.ban.lasts} by ${a.ban.by}${a.ban.why ? ': ' + a.ban.why : ''}`),
    a.mute && h('p', { class: 'error' }, `Muted ${a.mute.lasts} by ${a.mute.by}${a.mute.why ? ': ' + a.mute.why : ''}`),
    h('div', { class: 'bar' },
      h('button', { onclick: async () => {
        const v = await ask({ title: `Role of ${name}`, text: 'The role covers all characters and devices on this account.', fields: [{ name: 'role', label: 'Role', options: Object.entries(ROLES), value: a.role }], ok: 'Set role' });
        if (v && v.role !== a.role) act({ op: 'role', id, ...v });
      } }, 'Change role'),
      h('button', { disabled: !on, onclick: () => warn(name, id) }, 'Warn'),
      h('button', { class: 'danger', disabled: !on, onclick: () => kick(name, { id }) }, 'Kick'),
      a.mute ? h('button', { onclick: () => act({ op: 'unmute', id }) }, 'Unmute') : h('button', { class: 'danger', onclick: penalize('mute', `Mute ${name}?`, 'They can play, but not chat, send mail or post.', '30m') }, 'Mute'),
      a.ban ? h('button', { onclick: () => act({ op: 'unban', id }) }, 'Lift ban') : h('button', { class: 'danger', onclick: penalize('ban', `Ban ${name}?`, 'This keeps out every character and device on the account, and sends away anyone playing on it.', '7d') }, 'Ban')),
    a.discord && [
      h('h3', {}, 'Discord'),
      h('p', {}, a.discord.name, h('span', { class: 'soft' }, ` ID ${a.discord.id}, linked `, when(a.discord.since))),
      h('div', { class: 'bar' }, h('button', { class: 'danger', onclick: async () => {
        if (await ask({ title: `Unlink ${name} from Discord?`, text: 'What they say on Discord shows under their Discord name again, and a mute or ban here no longer holds there. They can link again.', ok: 'Unlink', danger: true })) act({ op: 'unlink', id });
      } }, 'Unlink from Discord'))],
    h('h3', {}, 'Characters'),
    names.length ? table(['#Slot', 'Name', '#Level', 'Class', 'Volume', 'Last saved'], names.map((c) => h('tr', {},
      h('td', { class: 'num' }, c.slot), h('td', {}, link(c.name, 'character', id, c.slot), onTag(online(id, c.slot))), h('td', { class: 'num' }, c.level), h('td', {}, c.class), h('td', {}, `Vol. ${c.volume}`), h('td', {}, when(c.saved)))))
      : h('p', { class: 'soft' }, 'None.'),
    a.deleted.length ? [h('h3', {}, 'Deleted'), deletedTable(a.deleted, false)] : null,
    h('h3', {}, 'Devices'),
    a.devices.length ? table(['Device', 'First seen', 'Last seen'], a.devices.map((d, i) => h('tr', {}, h('td', {}, `Device ${i + 1}`), h('td', {}, when(d.since)), h('td', {}, when(d.seen)))))
      : h('p', { class: 'soft' }, 'None: only a link code opens this account.'),
    h('div', { class: 'bar' },
      h('button', { onclick: async () => {
        if (!await ask({ title: `Make a link code for ${name}?`, text: 'Whoever has the code can play this account’s characters. Check the player is who they say. It works once, for a day or until the server restarts, and replaces any earlier code.', ok: 'Make code' })) return;
        const v = await act({ op: 'code', id });
        if (v) ask({ title: 'Link code', text: 'The player joins the server and chooses Enter a link code.', extra: h('p', { class: 'code' }, v.code), ok: 'Close', cancel: null });
      } }, 'Make a link code'),
      h('button', { class: 'danger', disabled: !a.devices.length, onclick: async () => {
        if (await ask({ title: `Forget every device of ${name}?`, text: 'Nobody can open this account until you give its player a link code. Use this when someone else has their key.', ok: 'Forget devices', danger: true })) act({ op: 'forget', id });
      } }, 'Forget all devices')),
    (names.length > 0 || a.deleted.length > 0 || a.devices.length > 0 || a.role !== 'player') && [
      h('h3', {}, 'Delete account'),
      h('p', { class: 'soft' }, on ? 'Deleting needs the player to be offline: kick them first.' : `Deletes ${count(names.length, 'character')} for good, and forgets the account’s devices and role.`),
      h('div', { class: 'bar' }, h('button', { class: 'danger', disabled: on, onclick: async () => {
        const text = `${names.length ? `This deletes ${names.map((c) => c.name).join(', ')} for good. ` : ''}${a.ban ? 'The ban and the devices stay, so the player can’t come back as someone new.' : 'The devices and role are forgotten, and the player starts over as someone new.'}${a.deleted.length ? ' Its deleted characters go too.' : ''} You can’t undo this.`;
        const v = await ask({ title: `Delete account ${a.account}?`, text, fields: [{ name: 'typed', label: `Type ${a.account} to confirm`, required: true }], ok: 'Delete account', danger: true });
        if (!v) return;
        if (v.typed.toLowerCase() !== a.account) return toast('Not deleted: that isn’t the account’s number.');
        act({ op: 'delete-account', id }, 'accounts');
      } }, 'Delete account'))],
  ];
}

async function character(id, slot) {
  const v = await api(`character?id=${encodeURIComponent(id)}&slot=${slot}`);
  const c = v.character, on = online(id, c.slot), me = { id, slot: c.slot };
  const list = (l) => l.length ? table(['Item', '#Count'], l.map((i) => h('tr', {}, h('td', {}, i.name), h('td', { class: 'num' }, i.count)))) : h('p', { class: 'soft' }, 'None.');
  return [
    back(`Account ${v.account}`, 'account', id),
    h('h2', {}, c.name, onTag(on)),
    h('p', { class: 'soft' }, `Level ${c.level} ${c.class} · slot ${c.slot} · as last saved, ${when(c.saved)}`),
    h('div', { class: 'bar' },
      h('button', { onclick: () => give(c.name, id, c.slot, on) }, 'Give an item'),
      h('button', { disabled: on, onclick: async () => {
        const a = await ask({ title: `Rename ${c.name}`, text: 'The player sees the new name the next time they join.', fields: [{ name: 'name', label: 'New name', value: v.save_name, required: true, most: 14 }], ok: 'Rename' });
        if (a && (a.name !== v.save_name || a.name !== c.name)) act({ op: 'rename', ...me, ...a });
      } }, 'Rename'),
      h('button', { disabled: on || !v.backups.length, onclick: async () => {
        const a = await ask({ title: `Roll ${c.name} back?`, text: 'The character becomes what it was in the backup. What it is now goes to the deleted characters, kept for 30 days.', fields: [{ name: 'backup', label: 'Backup', options: v.backups.map((b) => [b, stamp(b)]) }], ok: 'Roll back', danger: true });
        if (a) act({ op: 'rollback', ...me, ...a });
      } }, 'Roll back'),
      h('button', { class: 'danger', disabled: on, onclick: async () => {
        if (await ask({ title: `Delete ${c.name}?`, text: 'You can restore the character for 30 days.', ok: 'Delete', danger: true })) act({ op: 'delete', ...me }, 'account', id);
      } }, 'Delete')),
    on && h('p', { class: 'soft' }, 'Renaming, rolling back and deleting need the player to be offline.'),
    h('div', { class: 'columns' },
      h('div', {},
        h('h3', {}, 'Character'),
        h('dl', { class: 'facts' }, [['Max HP', v.max_hp], ['Max SP', v.max_sp], ['GP', v.gold.toLocaleString()],
          ['Story', v.story ? `Vol. ${v.story.volume}, ${count(v.story.events, 'event')} complete` : 'Unknown'], v.save_name !== c.name && ['Own name', v.save_name]].filter(Boolean).map(([k, x]) => [h('dt', {}, k), h('dd', {}, x)])),
        h('h3', {}, 'Equipment'),
        h('dl', { class: 'facts' }, v.gear.map((g) => [h('dt', {}, g.part), h('dd', {}, g.name || h('span', { class: 'soft' }, 'None'))]))),
      h('div', {}, h('h3', {}, `Bag (${v.items.length} of 40)`), list(v.items)),
      h('div', {}, h('h3', {}, 'Key items'), list(v.key_items), v.gifts.length > 0 && [h('h3', {}, 'Gifts waiting'), list(v.gifts)])),
  ];
}

const deletedTable = (l, accounts) => table(['Name', accounts ? 'Account' : '#Slot', 'Deleted', ''], l.map((d) => h('tr', {},
  h('td', {}, d.name), accounts ? h('td', { class: 'mono' }, link(d.account, 'account', d.id)) : h('td', { class: 'num' }, d.slot), h('td', {}, when(d.at)),
  h('td', {}, h('button', { onclick: () => act({ op: 'restore', number: d.number }) }, 'Restore')))));

async function deleted() {
  const v = await api('deleted');
  return [h('p', { class: 'soft' }, `Deleted characters are kept for ${v.days} days. Rolled-back characters leave their earlier version here too.`),
    v.deleted.length ? deletedTable(v.deleted, true) : h('p', { class: 'empty' }, 'No deleted characters.')];
}

async function reports() {
  const v = await api('reports');
  const one = (r) => h('section', { class: 'report' },
    h('h3', {}, `${r.number}: `, r.id ? link(r.name, 'account', r.id) : r.name),
    h('p', {}, r.why),
    h('p', { class: 'soft' }, 'Reported by ', r.by_id ? link(r.by, 'account', r.by_id) : r.by, ', ', when(r.at), r.done ? `. Closed by ${r.done_by}, ` : '', r.done ? when(r.done) : ''),
    r.lines.length ? h('ol', { class: 'lines' }, r.lines.map((l) => h('li', {}, l.replace(/^\S+/, stamp)))) : h('p', { class: 'empty' }, 'They wrote nothing the player could read in the hour before.'),
    !r.done && h('div', { class: 'row-actions' }, h('button', { onclick: () => act({ op: 'report-done', number: r.number }) }, 'Close report')));
  return [h('p', { class: 'soft' }, 'What players reported, with what the reported player wrote in the hour before that the other could read. Open the account to warn, mute or ban. Closed reports are kept for 90 days.'),
    v.waiting.length ? v.waiting.map(one) : h('p', { class: 'empty' }, 'No reports are waiting.'),
    v.closed.length ? [h('h3', {}, 'Closed'), v.closed.map(one)] : null];
}

async function record() {
  const v = await api('record');
  return v.lines.length ? h('ol', { class: 'lines' }, v.lines.map((l) => h('li', {}, l))) : h('p', { class: 'empty' }, 'Nothing yet. What staff do in the game’s chat and here is listed, newest first.');
}

async function admins() { // (the owner's)
  const v = await api('logins');
  const invite = async (name) => {
    const a = name ? (await ask({ title: `Start ${name}’s login over?`, text: 'Their password and authenticator stop working now. They set new ones with the code you get.', ok: 'Make code', danger: true })) && { name }
      : await ask({ title: 'Invite an admin', text: 'They can do everything on this panel except manage these logins.', fields: [{ name: 'name', label: 'Name (letters, digits, - and _)', required: true, most: 24 }], ok: 'Invite' });
    if (!a) return;
    if (!name && v.logins.some((l) => l.name.toLowerCase() === a.name.toLowerCase())) return toast(`${a.name} has a login already. Use Start over.`);
    const r = await act({ op: 'invite', name: a.name });
    if (r) ask({ title: `Invite for ${a.name}`, text: 'Send it privately. They open this panel’s address, choose I have an invite code, and set a password. It works once, for a day, and isn’t shown again.', extra: h('p', { class: 'code' }, r.code), ok: 'Close', cancel: null });
  };
  return [
    h('div', { class: 'bar' }, h('button', { class: 'primary', onclick: () => invite() }, 'Invite an admin')),
    v.logins.length ? table(['Name', 'Login', 'Last sign-in', ''], v.logins.map((l) => h('tr', {},
      h('td', {}, l.name), h('td', {}, l.ready ? 'Ready' : l.invited ? 'Invited' : 'Invite ran out'), h('td', {}, when(l.seen)),
      h('td', {}, h('div', { class: 'row-actions' }, h('button', { onclick: () => invite(l.name) }, 'Start over'),
        h('button', { class: 'danger', onclick: async () => {
          if (await ask({ title: `Remove ${l.name}’s login?`, text: 'They’re signed out at once and can’t sign in again.', ok: 'Remove', danger: true })) act({ op: 'remove-login', name: l.name });
        } }, 'Remove'))))))
      : h('p', { class: 'empty' }, 'No admins yet. An admin signs in with their own name, password and authenticator app, from anywhere the panel can be reached.'),
  ];
}

// ---- Drawing ----

const LIVE = { players, places, place };
const READ = { accounts, account, character, reports, deleted, record, admins };
const UNDER = { place: 'places', account: 'accounts', character: 'accounts' };
let pressed = false, turn = 0;
addEventListener('pointerdown', () => { pressed = true; });
for (const e of ['pointerup', 'pointercancel']) addEventListener(e, () => setTimeout(() => { pressed = false; }));

function show(kids) { // (what had the focus keeps it)
  const was = document.activeElement, k = was && was.dataset && was.dataset.k, caret = was && was.type === 'search' ? was.selectionStart : null;
  $('main').replaceChildren(...[kids].flat(Infinity).filter(Boolean));
  const now = k && $('main').querySelector(`[data-k="${CSS.escape(k)}"]`);
  if (now) { now.focus({ preventScroll: true }); if (caret !== null) now.setSelectionRange(caret, caret); }
}

function frame() {
  const v = live.server;
  document.title = `${v.name}: server panel`;
  $('server-name').textContent = v.name;
  $('numbers').textContent = [`${live.players.length} of ${v.max_players} players`, `${count(live.places.length, 'place')} open`, `up ${lasted(v.up)}`,
    `${v.frame_ms.toFixed(1)} of ${v.frame_budget_ms.toFixed(1)} ms a frame`, v.stopping !== null && `stopping in ${v.stopping} s`, live.me && `signed in as ${live.me}`].filter(Boolean).join(' · ');
  const [page] = route();
  $('tabs').replaceChildren(...TABS.concat(live.me ? [] : [['admins', 'Admins']]).map(([k, t]) => h('a', { href: '#' + k, 'aria-current': (UNDER[page] || page) === k ? 'page' : null }, t)));
}

async function refresh(all) {
  const mine = all ? ++turn : turn;
  const [page, ...rest] = route();
  try {
    const v = await api('live' + (page === 'place' ? '?place=' + encodeURIComponent(rest[0]) : ''));
    if (mine !== turn) return;
    live = v;
    $('lost').hidden = true;
    if (page === 'admins' && live.me) return go('players'); // (the owner's page, left open by them)
    frame();
    if (LIVE[page]) {
      const now = JSON.stringify([page, live.players, live.places, live.towns, live.place]);
      if (all || (now !== drawn && !pressed)) { show(LIVE[page]()); drawn = now; }
    } else {
      // (read again when someone comes or goes: what can be done with them changes)
      const now = JSON.stringify([page, live.players.map((p) => [p.id, p.slot])]);
      const changed = now !== drawn && !pressed && !$('dialog').open && !['record', 'deleted', 'admins'].includes(page);
      if (!all && !changed) return;
      const kids = await READ[page](...rest);
      if (mine === turn) { show(kids); drawn = now; }
    }
  } catch (e) {
    if ($('app').hidden || mine !== turn) return;
    $('lost').textContent = e instanceof TypeError ? 'The server isn’t answering. Trying again…' : e.message;
    $('lost').hidden = false;
  }
}

let timer;
async function loop() {
  clearTimeout(timer);
  if (!$('app').hidden && !document.hidden) await refresh(false);
  timer = setTimeout(loop, 2000);
}

let local = false; // on the server's own machine: its key works
const nearby = () => location.protocol === 'https:' || /^(localhost|127\.|10\.|192\.168\.|169\.254\.|172\.(1[6-9]|2\d|3[01])\.|\[)/.test(location.hostname);

/// A QR code from its rows (the server's qr.rs), dark on light whatever the page's colours.
function qr(rows) {
  const edge = 4, scale = 5, side = (rows.length + edge * 2) * scale;
  const c = h('canvas', { class: 'qr', width: side, height: side, role: 'img', 'aria-label': 'QR code of the key below, for an authenticator app' });
  const g = c.getContext('2d');
  g.fillStyle = '#fff';
  g.fillRect(0, 0, side, side);
  g.fillStyle = '#000';
  rows.forEach((r, y) => [...r].forEach((m, x) => { if (m === '1') g.fillRect((x + edge) * scale, (y + edge) * scale, scale, scale); }));
  return c;
}

/// The sign-in card: `way` is name, key, invite or setup (`given`: the invite's code, name and app secret).
function login(way, given) {
  const error = h('p', { class: 'error', role: 'alert' });
  const inputs = {};
  const field = (name, label, props) => { inputs[name] = h('input', { name, required: true, ...props }); return h('label', {}, label, inputs[name]); };
  const code = () => field('code', 'Code from your authenticator app', { inputmode: 'numeric', autocomplete: 'one-time-code', maxlength: 7 });
  const other = (text, to) => h('button', { type: 'button', class: 'link', onclick: () => login(to) }, text);
  const card = {
    name: () => ['Sign in', null, [field('name', 'Name', { autocomplete: 'username', maxlength: 24 }), field('password', 'Password', { type: 'password', autocomplete: 'current-password' }), code()]],
    key: () => ['Sign in', ['With the key in ', h('code', {}, 'panel-key.txt'), ', in the server’s data folder. It works on this machine only.'], [field('key', 'Key', { type: 'password', autocomplete: 'current-password' })]],
    invite: () => ['Continue', 'The server’s owner gives you an invite code. It works once, for a day.', [field('invite', 'Invite code', { autocomplete: 'off' })]],
    setup: () => ['Finish', [`Hello, ${given.name}. Scan this with an authenticator app, such as Google Authenticator or Aegis. If this page is on your phone, `, h('a', { href: given.link }, 'open it in the app'), '. Or type the key under it into the app as a setup key, time based.'],
      [given.qr && qr(given.qr), h('p', { class: 'secret' }, given.secret.match(/.{1,4}/g).join(' ')), h('input', { type: 'text', name: 'username', autocomplete: 'username', value: given.name, hidden: true }),
        field('password', 'Choose a password (12 characters or more)', { type: 'password', autocomplete: 'new-password', minlength: 12, maxlength: 200 }),
        field('again', 'The password again', { type: 'password', autocomplete: 'new-password' }), code()]],
  }[way]();
  const go = async () => {
    const v = Object.fromEntries(Object.entries(inputs).map(([k, el]) => [k, /password|again/.test(k) ? el.value : el.value.trim()]));
    if (way === 'setup') {
      if (v.password !== v.again) throw new Error('The two passwords differ.');
      await api('setup', { invite: given.invite, password: v.password, code: v.code });
    } else if (way === 'invite') return login('setup', { ...await api('invite', v), invite: v.invite });
    else await api('login', v);
    return showApp();
  };
  const button = h('button', { class: 'primary' }, card[0]);
  const f = $('login');
  f.onsubmit = async (e) => {
    e.preventDefault();
    error.textContent = '';
    button.disabled = true;
    try { await go(); } catch (err) { error.textContent = err instanceof TypeError ? 'The server isn’t answering.' : err.message; }
    button.disabled = false;
  };
  f.replaceChildren(h('h1', {}, way === 'setup' ? 'Set up your login' : 'Aura server panel'), ...(nearby()
    ? [card[1] && h('p', {}, card[1]), ...card[2], error, button,
      h('div', { class: 'others' }, way !== 'name' && way !== 'setup' && other('Sign in with your name', 'name'), way === 'name' && other('I have an invite code', 'invite'), way === 'name' && local && other('Use the server’s key', 'key'))]
    : [h('p', {}, 'This page was opened without https, so a password could be read on the way. Open it over https to sign in.')]).filter(Boolean));
  const first = f.querySelector('input:not([hidden])');
  if (first) first.focus();
}

async function showLogin() {
  $('app').hidden = true;
  if ($('dialog').open) $('dialog').close();
  if (!$('login').hidden) return;
  $('login').hidden = false;
  live = null;
  local = await api('hello').then((v) => v.local, () => false);
  login(local ? 'key' : 'name');
}
async function showApp() {
  $('login').hidden = true;
  $('app').hidden = false;
  $('main').replaceChildren();
  await refresh(true);
}

$('logout').addEventListener('click', async () => { await api('logout', {}).catch(() => {}); showLogin(); });
$('backup').addEventListener('click', () => act({ op: 'backup' }));
$('say').addEventListener('click', async () => {
  const a = await ask({ title: 'Message everyone', text: 'It shows in every player’s chat, from the server.', fields: [{ name: 'text', label: 'Message', required: true, most: 70 }], ok: 'Send' });
  if (a) act({ op: 'say', ...a });
});
addEventListener('hashchange', () => { if (!$('app').hidden) { $('main').replaceChildren(); refresh(true); $('main').focus({ preventScroll: true }); } });
document.addEventListener('visibilitychange', () => { if (!document.hidden) loop(); });

api('live').then(showApp, showLogin);
loop();
