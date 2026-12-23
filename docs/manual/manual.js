/* Tonkori DAW user's manual: the reader.
   The manual is data beside this file, so it can be brought up to date one file at a time:
     manual.json        the edition, the parts and chapters, and what changed
     chapters/*.md      one Markdown file per chapter
     ref/*.json         tables generated from the app's source by tools/build_ref.py (menus, keys, schemes, measures)
     fig/*.svg, img/*   drawings (they take the scheme's colours) and the app's own images
     ref/fx.json ...    what tools/build_app.py takes from the app itself: every processor's controls and presets, the
                        factory chains, the menus as they open, and shots/*.webp, the app's windows in Paper and Ink
   Marks added to Markdown:
     [[Cmd Opt M]]                      a key; {{Window > Mixer}} a menu path; ### {{File > Save}} a command's own entry
     <figure data-shot="win-mixer">     a picture of the app (Paper or Ink, as the page is); win-menu-file draws that menu
     <div data-fx="eq.parametric">      a processor's window and its facts; data-fxpresets, its factory presets
     ```fx eq.parametric                its controls, one a line: id | name | what it does. * stands for a band's number;
                                        ranges and defaults come from ref/fx.json */
(function () {
  'use strict';
  const $ = (s, r) => (r || document).querySelector(s);
  const el = (tag, attrs, html) => { const e = document.createElement(tag); if (attrs) for (const k in attrs) e.setAttribute(k, attrs[k]); if (html != null) e.innerHTML = html; return e; };
  const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  const slug = s => s.toLowerCase().replace(/&[a-z]+;/g, ' ').replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '').slice(0, 60);
  const store = { get(k) { try { return localStorage.getItem(k); } catch (e) { return null; } }, set(k, v) { try { v == null ? localStorage.removeItem(k) : localStorage.setItem(k, v); } catch (e) {} } };
  /* Packed into one file (tools/pack.py, for the app's Help menu), the page carries its own files and asks the network for none. */
  const PACK = window.TONKORI_MANUAL || null;
  const asset = url => PACK ? PACK.files[url] || '' : url;
  const cache = {};
  const text = url => cache[url] || (cache[url] = PACK ? (url in PACK.text ? Promise.resolve(PACK.text[url]) : Promise.reject(new Error(url))) : fetch(url, { cache: 'no-cache' }).then(r => { if (!r.ok) throw new Error(url + ' ' + r.status); return r.text(); }));
  const parsed = {}, json = url => parsed[url] || (parsed[url] = text(url).then(JSON.parse));

  let M = null, chapters = [], current = null, keyset = store.get('tonkori-manual-keys') || 'live';
  const lane = $('#lane'), page = $('#page'), heads = $('#heads'), insp = $('#insp'), win = $('#win');

  // ---------------------------------------------------------------- Markdown, with keys and menu paths
  const keys = s => s.trim().split(/\s+/).map(k => '<kbd>' + esc(k) + '</kbd>').join('');
  function pre(md) {
    return md.replace(/\[\[([^\]\n]+)\]\]/g, (m, k) => k.split(' / ').map(keys).join(' or '))
             .replace(/\{\{([^}\n]+)\}\}/g, (m, p) => '<span class="mp">' + p.split(/\s*>\s*/).map(esc).join('<i>›</i>') + '</span>').replace(/\.\.\.<\/span>\.(?!\.)/g, '...</span>');
  }
  const fxRows = [];
  function fence(md) {
    return md.replace(/```fx (\S+)\n([\s\S]*?)```/g, (m, id, body) => {
      const rows = body.trim().split('\n').map(l => { const c = l.split('|').map(x => x.trim()); return { ids: c[0].split(/\s*,\s*/), name: c[1] || '', what: c.slice(2).join('|') }; });
      return '<div data-fxtable="' + id + '" data-i="' + (fxRows.push(rows) - 1) + '"></div>';
    });
  }
  const inline = t => window.marked ? window.marked.parseInline(pre(t)) : pre(t);
  function render(md) {
    md = pre(fence(md));
    if (window.marked) return window.marked.parse(md, { gfm: true, headerIds: false, mangle: false });
    // without the Markdown library the chapter still reads: headings and paragraphs
    return md.split(/\n{2,}/).map(b => { const h = /^(#{1,4})\s+(.*)$/.exec(b); return h ? '<h' + h[1].length + '>' + h[2] + '</h' + h[1].length + '>' : '<p>' + b.replace(/\n/g, '<br>') + '</p>'; }).join('\n');
  }

  // ---------------------------------------------------------------- tables drawn from the app's own data
  const keyCell = (ks) => ks && ks.length ? ks.map(keys).join(' <span class="i3">or</span> ') : '';
  function menuRows(items, depth, onlyKeyed) {
    let h = '';
    for (const x of items) {
      if (x.sep || x.head) continue;
      const cls = depth ? ' class="in' + (depth > 1 ? '2' : '') + '"' : '';
      if (x.sub) {
        const inner = menuRows(x.items || [], depth + 1, onlyKeyed);
        if (onlyKeyed && !inner) continue;
        h += '<tr class="sub' + (depth ? ' in' : '') + '"><td colspan="2">' + esc(x.sub) + (x.note && !onlyKeyed ? ' <span class="note" style="text-transform:none;letter-spacing:0;font-weight:400">: ' + esc(x.note) + '</span>' : '') + '</td></tr>' + inner;
      } else {
        const ks = (x.keys || {})[keyset];
        if (onlyKeyed && !(ks && ks.length)) continue;
        h += '<tr' + cls + '><td>' + esc(x.name) + '</td><td class="k">' + keyCell(ks) + '</td></tr>';
      }
    }
    return h;
  }
  const setButtons = d => '<div class="sets" role="group" aria-label="Shortcut set">' + Object.keys(d.sets).map(id =>
    '<button type="button" data-set="' + id + '" aria-pressed="' + (id === keyset) + '">' + esc(d.sets[id]) + (id === 'live' ? ' (default)' : '') + '</button>').join('') + '</div>';
  /* the keys on this page are those of the set chosen here */
  function drawKeyset(box) { json('ref/menus.json').then(d => { box.innerHTML = '<p class="find">The keys on this page are for this shortcut set:</p>' + setButtons(d); setClicks(box); }); }
  function setClicks(box) {
    box.querySelectorAll('.sets button').forEach(b => b.addEventListener('click', () => { keyset = b.dataset.set; store.set('tonkori-manual-keys', keyset); recommand();
      page.querySelectorAll('[data-ref="keyset"]').forEach(drawKeyset); page.querySelectorAll('[data-ref="menus"],[data-ref="keys"]').forEach(x => drawMenus(x, x.dataset.ref === 'keys')); }));
  }
  function drawMenus(box, onlyKeyed) {
    json('ref/menus.json').then(d => {
      let h = setButtons(d);
      for (const m of d.menus) {
        const rows = menuRows(m.items, 0, onlyKeyed);
        if (!rows) continue;
        h += '<div class="menu"><h3 id="menu-' + slug(m.menu) + '">' + esc(m.menu) + '</h3><div class="scroll"><table><thead><tr><th>Command</th><th>Keys, ' + esc(d.sets[keyset]) + ' set</th></tr></thead><tbody>' + rows + '</tbody></table></div></div>';
      }
      box.innerHTML = h;
      setClicks(box);
      inspector();
    }).catch(() => { box.innerHTML = '<p>The menu table could not be loaded.</p>'; });
  }
  // ---------------------------------------------------------------- the processors, from ref/fx.json
  const FX = () => json('ref/fx.json').then(l => { if (!l.by) { Object.defineProperty(l, 'by', { value: {} }); l.forEach(p => l.by[p.id] = p); } return l; });
  const match = (pat, id) => pat === id || new RegExp('^' + pat.replace(/[.+()]/g, '\\$&').replace(/[*?]/g, '\\d+') + '$').test(id);
  const same = a => a.every(x => x === a[0]);
  function rangeOf(q) { return q.kind === 'switch' ? 'Off, On' : q.choices ? (q.choices.length > 8 ? q.choices.length + ' choices' : q.choices.map(nb).join(' · ')) : nb(q.lo) + ' to ' + nb(q.hi); }
  const nb = t => String(t).replace(/ /g, '\u00a0');
  function drawFxTable(box) {
    FX().then(l => {
      const p = l.by[box.dataset.fxtable], rows = fxRows[+box.dataset.i], used = new Set(); if (!p) { box.remove(); return; }
      let h = '<div class="scroll"><table class="fx"><thead><tr><th>Control</th><th>Range</th><th>Default</th><th>What it does</th></tr></thead><tbody>';
      for (const r of rows) {
        const qs = p.params.filter(q => !used.has(q.id) && r.ids.some(i => match(i, q.id))); qs.forEach(q => used.add(q.id)); if (!qs.length) continue;
        const rg = qs.map(rangeOf), df = qs.map(q => q.def), many = qs.find(q => q.choices && q.choices.length > 8);
        h += '<tr><td>' + esc(r.name) + '</td><td>' + esc(same(rg) ? rg[0] : rg.filter((x, i) => rg.indexOf(x) === i).join('; ')) + '</td><td>' + esc(same(df) ? nb(df[0]) : df.map(nb).join(', ')) + '</td><td>' + inline(r.what) +
          (many ? '<details class="ch"><summary>The ' + many.choices.length + ' choices</summary>' + many.choices.map(esc).join(' · ') + '</details>' : '') + '</td></tr>';
      }
      box.innerHTML = h + '</tbody></table></div>';
    });
  }
  function drawFx(box, ch) {
    FX().then(l => {
      const p = l.by[box.dataset.fx]; if (!p) { box.remove(); return; }
      const shot = 'fx-' + p.id.toLowerCase().replace(/\./g, '-');
      const facts = ['<b>' + esc(p.category) + '</b>', p.latency ? p.latency + ' samples of delay at 48 kHz, compensated' : 'no delay', p.key ? 'key input' : '', p.presets ? p.presets + ' factory presets' : ''].filter(Boolean);
      box.innerHTML = '<p class="facts">' + facts.join(' <i>·</i> ') + '</p><p class="find">Find it: <b>+</b> <i>›</i> Tonkori Built-in <i>›</i> ' + esc(p.category) + ' <i>›</i> ' + esc(p.name) + '</p>';
      const f = el('figure', { class: 'wide', 'data-shot': shot }, '<figcaption>' + esc(p.name) + (p.shown ? ', with its preset <em>' + esc(p.shown) + '</em>' : '') + (p.kind === 'effect' ? ' and music passing through it.' : ', playing.') + '</figcaption>');
      box.appendChild(f); picture(f, ch);
      json('ref/shots.json').then(sz => { if (!sz[shot + '-lid-paper']) return; const g = el('figure', { class: 'wide', 'data-shot': shot + '-lid' }, '<figcaption>The same, with its lid lifted.</figcaption>'); box.appendChild(g); picture(g, ch); });
      if (p.tolerances && p.tolerances.length) {
        const band = t => t.relative ? '±' + Math.round(t.band * 100) + '%' + (t.unit && !/Push/.test(t.unit) ? ' of ' + (Math.round(t.nominal * 100) / 100) + ' ' + t.unit : '') : '±' + t.band + (t.unit === '%' ? '%' : ' ' + t.unit + (t.unit === 'cent' && t.band !== 1 ? 's' : ''));
        box.appendChild(el('details', { class: 'more' }, '<summary>What its serial sets</summary><table><tbody>' + p.tolerances.map(t => '<tr><td>' + esc(t.name) + '</td><td>' + esc(band(t)) + '</td></tr>').join('') + '</tbody></table>' +
          (p.serialAlso ? '<p>And ' + esc(p.serialAlso) + '.</p>' : '')));
      } else if (p.serialAlso) box.appendChild(el('p', {}, 'Its serial sets ' + esc(p.serialAlso) + '.'));
    });
  }
  function drawFxPresets(box) {
    FX().then(l => {
      const p = l.by[box.dataset.fxpresets]; if (!p || !p.presets) { box.remove(); return; }
      const d = el('details', { class: 'more' }, '<summary>Its ' + p.presets + ' factory presets</summary><div></div>'); box.appendChild(d);
      d.addEventListener('toggle', () => { const t = d.querySelector('div'); if (!d.open || t.innerHTML) return;
        json('ref/presets.json').then(all => { let h = '', c = null;
          for (const r of all[p.id]) { if (r.c !== c) { h += (c === null ? '' : '</tbody></table>') + '<h4>' + esc(c = r.c) + '</h4><table class="pre"><tbody>'; } h += '<tr><td>' + esc(r.n) + '</td><td>' + esc(r.d) + (r.b ? '<small>' + esc(r.b) + '</small>' : '') + '</td></tr>'; }
          t.innerHTML = h + '</tbody></table>'; }); });
    });
  }
  function drawProcessors(box) {
    FX().then(l => { const cats = {}; l.forEach(p => (cats[p.category] = cats[p.category] || []).push(p));
      box.innerHTML = Object.keys(cats).map(c => '<h3>' + esc(c) + '</h3><table class="pre"><tbody>' + cats[c].map(p => '<tr><td>' + (p.at ? '<a href="#' + p.at + '">' + esc(p.name) + '</a>' : esc(p.name)) + '</td><td>' + esc(p.blurb) + '</td></tr>').join('') + '</tbody></table>').join('');
      inspector(); });
  }
  function drawChains(box) {
    json('ref/chains.json').then(l => { let h = '', c = null;
      for (const x of l.map((x, i) => [x, i]).sort((a, b) => a[0].c === b[0].c ? a[1] - b[1] : l.findIndex(y => y.c === a[0].c) - l.findIndex(y => y.c === b[0].c)).map(x => x[0])) {
        if (x.c !== c) h += '<h3>' + esc(c = x.c) + '</h3>';
        h += '<div class="chain"><b>' + esc(x.n) + '</b><p>' + esc(x.d) + '</p><ol>' + x.i.map(i => '<li>' + (i[2] ? '<a href="#' + i[2] + '">' + esc(i[0]) + '</a>' : esc(i[0])) + (i[1] ? '<small>' + esc(i[1]) + '</small>' : '') + '</li>').join('') + '</ol></div>';
      }
      box.innerHTML = h; box.querySelectorAll('h3').forEach(x => { x.id = x.id || 'chains-' + slug(x.textContent); }); inspector(); });
  }

  // ---------------------------------------------------------------- pictures of the app, menus as they open, commands
  const LIGHT = ['Paper', 'Concrete', 'Glass'], night = matchMedia('(prefers-color-scheme: dark)');
  function tone() { const s = document.documentElement.getAttribute('data-scheme'), t = document.documentElement.getAttribute('data-theme'); document.documentElement.setAttribute('data-tone', (s ? LIGHT.includes(s) : t ? t === 'light' : !night.matches) ? 'light' : 'dark'); }
  if (night.addEventListener) night.addEventListener('change', tone);
  /* figures are numbered in the order they stand, whenever one arrives */
  function number(f, ch) {
    if (!ch) return; let n = 0;
    page.querySelectorAll('figure > figcaption').forEach(cap => { let b = cap.querySelector('b.no'); if (!b) { b = el('b', { class: 'no' }); cap.insertBefore(b, cap.firstChild); } b.textContent = 'Fig. ' + ch.no + '.' + (++n); });
  }
  function picture(f, ch) {
    const name = f.dataset.shot, m = /^win-menu-(.+?)(?:--(.+))?$/.exec(name);
    if (m) { f.classList.remove('wide'); f.classList.add('menupic'); json('ref/menus.json').then(d => { let x = d.menus.find(x => slug(x.menu) === m[1]); const trail = x ? [x.menu] : [];
      for (const part of (m[2] || '').split('--').filter(Boolean)) { x = x && (x.items || []).find(i => i.sub && slug(i.sub) === part); if (x) trail.push(x.sub); }
      if (!x) { f.remove(); return; } x = { menu: trail.join(' › '), items: x.items }; const o = f.querySelector('.mb'); if (o) o.remove(); f.insertBefore(menuPicture(x), f.firstChild); number(f, ch); }); return; }
    json('ref/shots.json').then(sz => {
      const a = sz[name + '-paper'], b = sz[name + '-ink']; if (!a && !b) { f.remove(); return; }
      number(f, ch);
      const cap = f.querySelector('figcaption'), alt = cap ? cap.textContent.replace(/^Fig\. [\d.]+/, '') : name, w = (a || b)[0];
      const make = (t, z, cls) => { const i = el('img', { src: asset('shots/' + name + '-' + t + '.webp'), width: z[0], height: z[1], alt: alt, loading: 'lazy', decoding: 'async', class: cls }); i.addEventListener('click', () => zoom(i)); return i; };
      const box = el('div', { class: 'shot' }); box.style.setProperty('--w', w + 'px');
      if (a && b) box.append(make('paper', a, 'lt'), make('ink', b, 'dk')); else box.append(a ? make('paper', a, '') : make('ink', b, ''));
      f.insertBefore(box, f.firstChild);
    }).catch(() => f.remove());
  }
  let big = null;
  function zoom(i) {
    if (!big) { big = el('dialog', { id: 'big', 'aria-label': 'The picture, enlarged' }); big.addEventListener('click', () => big.close()); document.body.appendChild(big); }
    big.innerHTML = ''; const c = el('img', { src: i.src, alt: i.alt }); c.style.width = Math.max(i.naturalWidth, 0) + 'px'; big.appendChild(c); big.showModal(); big.scrollTo(0, 0);
  }
  const mac = k => { const t = k.split(' '), m = { Cmd: '⌘', Shift: '⇧', Opt: '⌥', Ctrl: '⌃' }; return '<kbd>' + t.map(x => esc(m[x] || x)).join('') + '</kbd>'; };
  function menuPicture(x) {
    const rows = its => its.map(i => i.sep ? '<hr>' : i.head ? '<p class="hd">' + esc(i.head) + '</p>' :
      '<p><span>' + esc(i.sub || i.name) + '</span>' + (i.sub ? '<i>›</i>' : ((i.keys || {})[keyset] || []).slice(0, 1).map(mac).join('')) + '</p>').join('');
    return el('div', { class: 'mb', 'data-menu': x.menu }, '<div class="bar">' + esc(x.menu) + '</div><div class="drop">' + rows(x.items) + '</div>');
  }
  /* ### {{File > Save}}: the command's name, its keys in the chosen set, and where it is */
  function commands(root) {
    const hs = [...root.querySelectorAll('h3')].filter(h => h.children.length === 1 && h.firstElementChild.classList.contains('mp') && h.textContent === h.firstElementChild.textContent);
    hs.forEach(h => { const path = h.textContent.split('›'); h.classList.add('cmd'); h.dataset.path = path.join(' > '); h.dataset.name = path[path.length - 1];
      h.innerHTML = '<span class="n">' + esc(path[path.length - 1]) + '</span><span class="k"></span><small>' + path.slice(0, -1).map(esc).join(' <i>›</i> ') + '</small>'; });
    if (hs.length) recommand();
  }
  function recommand() {
    page.querySelectorAll('figure.menupic').forEach(f => picture(f, current));
    json('ref/menus.json').then(d => {
      const hs = page.querySelectorAll('h3.cmd'), by = {}; const walk = (its, p) => its.forEach(i => { const n = i.sub || i.name; if (!n) return; by[p + ' > ' + n] = i; if (i.items) walk(i.items, p + ' > ' + n); }); d.menus.forEach(m => walk(m.items, m.menu));
      hs.forEach(h => { const i = by[h.dataset.path]; h.querySelector('.k').innerHTML = i ? keyCell((i.keys || {})[keyset]) : ''; });
    });
  }
  function drawSchemes(box) {
    json('ref/schemes.json').then(list => {
      const now = document.documentElement.getAttribute('data-scheme') || '';
      box.className = 'swatches';
      box.innerHTML = list.map(s => '<button type="button" class="sw" data-name="' + s.name + '" aria-pressed="' + (s.name === now) + '" style="background:' + s.bg + ';color:' + s.text + '">' +
        '<div style="background:' + s.panel + '"><b>' + s.name + '</b><small style="color:' + s.textDim + '">' + esc(s.role) + ' · track colours: ' + s.clavier + '</small></div>' +
        '<p>' + s.tracks.map(c => '<i style="background:' + c + '"></i>').join('') + '</p>' +
        '<u style="color:' + s.textDim + '"><s style="background:' + s.record + '"></s>record <s style="background:' + s.meterRef + '"></s>reference <s style="background:' + s.play + '"></s>play</u></button>').join('');
      box.querySelectorAll('.sw').forEach(b => b.addEventListener('click', () => setScheme(b.dataset.name)));
    });
  }
  function drawMeasures(box) {
    json('ref/measures.json').then(d => {
      const max = 366, row = (v, blue) => '<div' + (blue ? ' class="bl"' : '') + ' style="width:' + (v / max * 78).toFixed(2) + '%"><span>' + v + '</span></div>';
      box.innerHTML = '<h4>Red series</h4><div class="ladder">' + d.red.map(v => row(v, false)).join('') + '</div><h4>Blue series</h4><div class="ladder">' + d.blue.map(v => row(v, true)).join('') + '</div>';
    });
  }
  function drawChanges(box) {
    box.innerHTML = (M.changes || []).map(c => '<h3>Edition ' + c.edition + ' <span class="i3" style="font-weight:400">· Build ' + c.build + ' · ' + esc(c.date) + '</span></h3><ul>' + c.items.map(i => '<li>' + render(i).replace(/^<p>|<\/p>\s*$/g, '') + '</li>').join('') + '</ul>').join('');
  }

  // ---------------------------------------------------------------- after a chapter is drawn
  function post(root, ch) {
    const used = {};
    root.querySelectorAll('h2,h3').forEach(h => { let id = slug(h.textContent) || 'section'; while (used[id]) id += '-2'; used[id] = 1; h.id = h.id || id; });
    root.querySelectorAll('blockquote').forEach(b => {
      const s = b.querySelector('p > strong:first-child'); const t = s ? s.textContent.toLowerCase() : '';
      if (/caution|careful|warning/.test(t)) b.classList.add('caution'); else if (/record/.test(t)) b.classList.add('record');
    });
    root.querySelectorAll('table').forEach(t => { if (t.parentElement.classList.contains('scroll')) return; const w = el('div', { class: 'scroll' }); t.replaceWith(w); w.appendChild(t); });
    commands(root);
    root.querySelectorAll('figure').forEach(f => {
      const cap = f.querySelector('figcaption');
      if (f.dataset.shot) { picture(f, ch); return; }
      number(f, ch);
      if (f.dataset.fig) { const d = el('div', { class: 'draw' }); f.insertBefore(d, f.firstChild); text(f.dataset.fig).then(svg => { d.innerHTML = svg; const s = d.querySelector('svg'); if (s && cap) { s.setAttribute('role', 'img'); s.setAttribute('aria-label', cap.textContent); } }).catch(() => { d.innerHTML = '<p style="padding:16px">This drawing could not be loaded.</p>'; }); }
      if (f.dataset.img) f.insertBefore(el('img', { src: asset(f.dataset.img), alt: cap ? cap.textContent : '', loading: 'lazy' }), f.firstChild);
    });
    root.querySelectorAll('[data-fx]').forEach(b => drawFx(b, ch)); root.querySelectorAll('[data-fxtable]').forEach(drawFxTable); root.querySelectorAll('[data-fxpresets]').forEach(drawFxPresets);
    root.querySelectorAll('[data-ref]').forEach(b => { const r = b.dataset.ref; if (r === 'keyset') drawKeyset(b); else if (r === 'processors') drawProcessors(b); else if (r === 'chains') drawChains(b); else if (r === 'menus') drawMenus(b, false); else if (r === 'keys') drawMenus(b, true); else if (r === 'schemes') drawSchemes(b); else if (r === 'measures') drawMeasures(b); else if (r === 'changes') drawChanges(b); });
  }
  function inspector() {
    const hs = page.querySelectorAll('article h2, article h3');
    let h = current ? '<h2>In this chapter</h2>' : '<h2>The manual</h2>';
    hs.forEach(x => { if (x.closest('.toc') || (x.tagName === 'H3' && /^(Controls|How to use it)$/.test(x.textContent))) return; h += '<a class="' + x.tagName.toLowerCase() + '" href="#' + (current ? current.id + '--' : 'cover--') + x.id + '">' + esc(x.dataset.name || x.textContent) + '</a>'; });
    const e = M.edition;
    h += '<dl><dt>App</dt><dd>' + esc(e.version) + ', Build ' + e.build + '</dd><dt>Manual</dt><dd>edition ' + e.manual + '</dd><dt>Updated</dt><dd>' + esc(e.updated) + '</dd></dl>';
    insp.innerHTML = h; spy();
  }
  function spy() {
    const max = lane.scrollHeight - lane.clientHeight;
    $('#skin i').style.width = (max > 0 ? Math.min(100, lane.scrollTop / max * 100) : 0) + '%';
    const links = insp.querySelectorAll('a'); if (!links.length) return;
    let on = null; const top = lane.getBoundingClientRect().top + 80;
    links.forEach(a => { const t = document.getElementById(a.getAttribute('href').split('--')[1]); if (t && t.getBoundingClientRect().top <= top) on = a; });
    links.forEach(a => a.classList.toggle('on', a === on));
  }
  lane.addEventListener('scroll', spy, { passive: true });

  // ---------------------------------------------------------------- the cover and the chapters
  function chrome(ch) {
    current = ch;
    heads.querySelectorAll('a').forEach(a => a.classList.toggle('on', !!ch && a.dataset.id === ch.id));
    document.querySelectorAll('#ruler li').forEach(li => li.classList.toggle('on', !!ch && li.dataset.id === ch.id));
    $('#st-ch').textContent = ch ? 'Chapter ' + ch.no + ' of ' + chapters.length + ': ' + ch.title : 'Cover';
    win.classList.remove('nav'); $('#menu').setAttribute('aria-expanded', 'false');
    const on = heads.querySelector('a.on'); if (on && on.scrollIntoView) on.scrollIntoView({ block: 'nearest' });
  }
  function land(section) {
    const t = section && document.getElementById(section);
    lane.scrollTop = 0; if (t) { lane.style.scrollBehavior = 'auto'; t.scrollIntoView(); lane.scrollTop -= 16; lane.style.scrollBehavior = ''; }
    spy();
  }
  function cover(section) {
    chrome(null);
    const e = M.edition, year = e.updated.slice(-4);
    let h = '<article><div class="cover"><img src="' + asset('img/splash.svg') + '" width="1200" height="750" alt="The Tonkori loading image: a tonkori with its five strings, a piano roll, an audio clip with fades, the layers of a note\'s harmonics, mixer strips, a microphone, the immersive speaker dome with a moving object, a temperature scale and the tree mark, on a dark ground">' +
      '<div><h1><small>User\'s manual</small>Tonkori DAW</h1><p><b>Version ' + esc(e.version) + ' · Build ' + e.build + '</b><br>Created by Mamoru Kobayakawa<br>© ' + year + ' Mamoru Kobayakawa</p></div></div>' +
      '<p class="lead" style="font-size:20px;line-height:33px;color:var(--ink-2);max-width:34em">' + esc(M.lead) + '</p><div class="toc">';
    let tc = 0;
    for (const p of M.parts) {
      h += '<h2 id="' + slug(p.title) + '">' + esc(p.title) + '</h2>';
      for (const c of p.chapters) h += '<a href="#' + c.id + '" style="--tc:var(--t' + (tc % 10) + ')"><i></i><s>' + String(c.no).padStart(2, '0') + '</s><div><b>' + esc(c.title) + '</b><span>' + esc(c.lead || '') + '</span></div></a>';
      tc++;
    }
    h += '</div><h2 id="this-edition">This edition</h2><div data-ref="changes"></div></article>';
    page.innerHTML = h; post(page, null); inspector(); land(section);
    document.title = 'Tonkori DAW user\'s manual';
  }
  function chapter(ch, section) {
    chrome(ch);
    text('chapters/' + ch.file).then(md => {
      if (current !== ch) return;
      const i = chapters.indexOf(ch), prev = chapters[i - 1], next = chapters[i + 1];
      let h = '<article><header class="head"><div class="no"><b>' + String(ch.no).padStart(2, '0') + '</b><span>' + esc(ch.part) + '</span></div><h1>' + esc(ch.title) + '</h1>' +
        (ch.lead ? '<p class="lead">' + esc(ch.lead) + '</p>' : '') +
        (ch.from ? '<ul class="from" aria-label="Where the mechanism comes from">' + ch.from.map(f => '<li>' + esc(f) + '</li>').join('') + '</ul>' : '') + '</header>' +
        (ch.art ? '<div class="art"><img src="' + asset(ch.art) + '" alt="' + esc(ch.artAlt || '') + '" width="1200" height="300"></div>' : '') +
        render(md.replace(/^#\s+.*\n/, '')) +
        '<nav class="next" aria-label="Next and previous chapter">' + (prev ? '<a href="#' + prev.id + '"><small>← ' + String(prev.no).padStart(2, '0') + '</small><b>' + esc(prev.title) + '</b></a>' : '<span></span>') +
        (next ? '<a href="#' + next.id + '" style="text-align:right"><small>' + String(next.no).padStart(2, '0') + ' →</small><b>' + esc(next.title) + '</b></a>' : '') + '</nav></article>';
      page.innerHTML = h; post(page, ch); inspector(); land(section);
      document.title = ch.title + ' · Tonkori DAW user\'s manual';
    }).catch(() => { page.innerHTML = '<article><h1>' + esc(ch.title) + '</h1><p>This chapter could not be loaded. Try again in a moment.</p></article>'; });
  }
  function route() {
    const [id, section] = decodeURIComponent(location.hash.replace(/^#/, '')).split('--');
    const ch = chapters.find(c => c.id === id);
    if (ch) { if (ch === current && section) land(section); else chapter(ch, section); }
    else if (current === null && page.querySelector('.cover') && section) land(section); else cover(section);
  }
  addEventListener('hashchange', route);

  // ---------------------------------------------------------------- the scheme (the app's eight, or Auto as the app's Paper / Ink)
  function setScheme(name) {
    if (name) document.documentElement.setAttribute('data-scheme', name); else document.documentElement.removeAttribute('data-scheme');
    tone();
    store.set('tonkori-manual-scheme', name || null); $('#scheme').value = name || '';
    document.querySelectorAll('.sw').forEach(b => b.setAttribute('aria-pressed', String(b.dataset.name === name)));
  }
  $('#scheme').addEventListener('change', e => setScheme(e.target.value));
  { const s = store.get('tonkori-manual-scheme'); if (s) document.documentElement.setAttribute('data-scheme', s); tone(); }

  // ---------------------------------------------------------------- search (every chapter's text, loaded the first time)
  const q = $('#q'), found = $('#found'); let index = null, hits = [];
  function build() {
    if (index) return index;
    return index = Promise.all(chapters.map(c => text('chapters/' + c.file).then(md => {
      const out = []; let cur = { ch: c, id: '', title: c.title, body: (c.lead || '') + ' ' };
      for (const line of md.split('\n')) {
        const h = /^(#{2,3})\s+(.*)$/.exec(line);
        if (h) { out.push(cur); cur = { ch: c, id: slug(h[2].replace(/[\[\]{}*`]/g, '')), title: h[2].replace(/[\[\]{}*`]/g, ''), body: '' }; }
        else if (!/^#\s/.test(line)) cur.body += line.replace(/<[^>]+>/g, ' ').replace(/[\[\]{}*`|]/g, ' ') + ' ';
      }
      out.push(cur); return out;
    }).catch(() => []))).then(a => a.flat());
  }
  function search() {
    const words = q.value.trim().toLowerCase().split(/\s+/).filter(Boolean);
    if (!words.length) { found.classList.remove('open'); return; }
    build().then(ix => {
      hits = ix.map(s => { const t = (s.title + ' ' + s.body).toLowerCase(); if (!words.every(w => t.includes(w))) return null;
        const inTitle = words.every(w => s.title.toLowerCase().includes(w)); const at = s.body.toLowerCase().indexOf(words[0]);
        return { s, score: (inTitle ? 0 : 10) + (s.id ? 1 : 0), snip: at < 0 ? s.body.slice(0, 110) : s.body.slice(Math.max(0, at - 40), at + 90) }; })
        .filter(Boolean).sort((a, b) => a.score - b.score).slice(0, 12);
      found.innerHTML = hits.length ? hits.map((h, i) => '<a role="option" class="' + (i ? '' : 'sel') + '" href="#' + h.s.ch.id + (h.s.id ? '--' + h.s.id : '') + '"><b>' + esc(h.s.title) + '</b><em>' + String(h.s.ch.no).padStart(2, '0') + ' ' + esc(h.s.ch.title) + '</em> · ' + esc(h.snip.replace(/\s+/g, ' ').trim()) + '…</a>').join('')
        : '<p>Nothing found for "' + esc(q.value) + '". Try one word, or look in the Menus chapter.</p>';
      found.classList.add('open');
    });
  }
  q.addEventListener('input', search); q.addEventListener('focus', () => { build(); if (q.value) search(); });
  q.addEventListener('keydown', e => { if (e.key === 'Enter' && hits.length) { location.hash = found.querySelector('a').getAttribute('href'); found.classList.remove('open'); q.blur(); } if (e.key === 'Escape') { found.classList.remove('open'); q.blur(); } });
  found.addEventListener('click', () => found.classList.remove('open'));
  document.addEventListener('click', e => { if (!e.target.closest('#found,#q')) found.classList.remove('open'); if (win.classList.contains('nav') && !e.target.closest('#heads,#menu')) win.classList.remove('nav'); });
  $('#menu').addEventListener('click', () => { const open = win.classList.toggle('nav'); $('#menu').setAttribute('aria-expanded', String(open)); });

  // ---------------------------------------------------------------- start
  json('manual.json').then(m => {
    M = m; let no = 0, tc = 0, hh = '', rr = '';
    for (const p of M.parts) {
      hh += '<h2>' + esc(p.title) + '</h2>';
      p.chapters.forEach((c, i) => { c.no = ++no; c.part = p.title; c.tc = tc % 10; chapters.push(c);
        hh += '<a href="#' + c.id + '" data-id="' + c.id + '" style="--tc:var(--t' + c.tc + ')"><i></i><s>' + String(c.no).padStart(2, '0') + '</s><span>' + esc(c.title) + '</span></a>';
        rr += '<li data-id="' + c.id + '"' + (i === 0 ? ' class="part"' : '') + '><a href="#' + c.id + '" title="' + esc(c.title) + '" aria-label="Chapter ' + c.no + ', ' + esc(c.title) + '">' + c.no + '</a></li>'; });
      tc++;
    }
    heads.innerHTML = hh; $('#ruler ol').innerHTML = rr;
    $('#st-build').textContent = M.edition.version + ' · Build ' + M.edition.build;
    $('#st-up').textContent = 'Manual edition ' + M.edition.manual + ', updated ' + M.edition.updated;
    json('ref/schemes.json').then(list => { const sel = $('#scheme'); list.forEach(s => sel.appendChild(el('option', { value: s.name }, s.name + ' · ' + esc(s.role)))); sel.value = store.get('tonkori-manual-scheme') || ''; }).catch(() => {});
    route();
  }).catch(() => { page.innerHTML = '<article><h1>Tonkori DAW user\'s manual</h1><p>The manual\'s contents could not be loaded. Try again in a moment.</p></article>'; });
})();
