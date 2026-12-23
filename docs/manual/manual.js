/* Tonkori DAW user's manual: the reader.
   The manual is data beside this file, so it can be brought up to date one file at a time:
     manual.json        the edition, the parts and chapters, and what changed
     chapters/*.md      one Markdown file per chapter
     ref/*.json         tables generated from the app's source by tools/build_ref.py (menus, keys, schemes, measures)
     fig/*.svg, img/*   drawings (they take the scheme's colours) and the app's own images
   Two marks are added to Markdown: [[Cmd Opt M]] is a key, {{Window > Mixer}} is a menu path. */
(function () {
  'use strict';
  const $ = (s, r) => (r || document).querySelector(s);
  const el = (tag, attrs, html) => { const e = document.createElement(tag); if (attrs) for (const k in attrs) e.setAttribute(k, attrs[k]); if (html != null) e.innerHTML = html; return e; };
  const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  const slug = s => s.toLowerCase().replace(/&[a-z]+;/g, ' ').replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '').slice(0, 60);
  const store = { get(k) { try { return localStorage.getItem(k); } catch (e) { return null; } }, set(k, v) { try { v == null ? localStorage.removeItem(k) : localStorage.setItem(k, v); } catch (e) {} } };
  const cache = {};
  const text = url => cache[url] || (cache[url] = fetch(url, { cache: 'no-cache' }).then(r => { if (!r.ok) throw new Error(url + ' ' + r.status); return r.text(); }));
  const json = url => text(url).then(JSON.parse);

  let M = null, chapters = [], current = null, keyset = store.get('tonkori-manual-keys') || 'live';
  const lane = $('#lane'), page = $('#page'), heads = $('#heads'), insp = $('#insp'), win = $('#win');

  // ---------------------------------------------------------------- Markdown, with keys and menu paths
  const keys = s => s.trim().split(/\s+/).map(k => '<kbd>' + esc(k) + '</kbd>').join('');
  function pre(md) {
    return md.replace(/\[\[([^\]\n]+)\]\]/g, (m, k) => k.split(' / ').map(keys).join(' or '))
             .replace(/\{\{([^}\n]+)\}\}/g, (m, p) => '<span class="mp">' + p.split(/\s*>\s*/).map(esc).join('<i>›</i>') + '</span>');
  }
  function render(md) {
    md = pre(md);
    if (window.marked) return window.marked.parse(md, { gfm: true, headerIds: false, mangle: false });
    // without the Markdown library the chapter still reads: headings and paragraphs
    return md.split(/\n{2,}/).map(b => { const h = /^(#{1,4})\s+(.*)$/.exec(b); return h ? '<h' + h[1].length + '>' + h[2] + '</h' + h[1].length + '>' : '<p>' + b.replace(/\n/g, '<br>') + '</p>'; }).join('\n');
  }

  // ---------------------------------------------------------------- tables drawn from the app's own data
  const keyCell = (ks) => ks && ks.length ? ks.map(keys).join(' <span class="i3">or</span> ') : '';
  function menuRows(items, depth, onlyKeyed) {
    let h = '';
    for (const x of items) {
      if (x.sep) continue;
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
  function drawMenus(box, onlyKeyed) {
    json('ref/menus.json').then(d => {
      let h = '<div class="sets" role="group" aria-label="Shortcut set">' + Object.keys(d.sets).map(id =>
        '<button type="button" data-set="' + id + '" aria-pressed="' + (id === keyset) + '">' + esc(d.sets[id]) + (id === 'live' ? ' (default)' : '') + '</button>').join('') + '</div>';
      for (const m of d.menus) {
        const rows = menuRows(m.items, 0, onlyKeyed);
        if (!rows) continue;
        h += '<div class="menu"><h3 id="menu-' + slug(m.menu) + '">' + esc(m.menu) + '</h3><div class="scroll"><table><thead><tr><th>Command</th><th>Keys, ' + esc(d.sets[keyset]) + ' set</th></tr></thead><tbody>' + rows + '</tbody></table></div></div>';
      }
      box.innerHTML = h;
      box.querySelectorAll('.sets button').forEach(b => b.addEventListener('click', () => { keyset = b.dataset.set; store.set('tonkori-manual-keys', keyset); document.querySelectorAll('[data-ref="menus"],[data-ref="keys"]').forEach(x => drawMenus(x, x.dataset.ref === 'keys')); }));
      inspector();
    }).catch(() => { box.innerHTML = '<p>The menu table could not be loaded.</p>'; });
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
    let n = 0;
    root.querySelectorAll('figure').forEach(f => {
      const cap = f.querySelector('figcaption');
      if (cap && ch) cap.insertAdjacentHTML('afterbegin', '<b>Fig. ' + ch.no + '.' + (++n) + '</b>');
      if (f.dataset.fig) { const d = el('div', { class: 'draw' }); f.insertBefore(d, f.firstChild); text(f.dataset.fig).then(svg => { d.innerHTML = svg; const s = d.querySelector('svg'); if (s && cap) { s.setAttribute('role', 'img'); s.setAttribute('aria-label', cap.textContent); } }).catch(() => { d.innerHTML = '<p style="padding:16px">This drawing could not be loaded.</p>'; }); }
      if (f.dataset.img) f.insertBefore(el('img', { src: f.dataset.img, alt: cap ? cap.textContent : '', loading: 'lazy' }), f.firstChild);
    });
    root.querySelectorAll('[data-ref]').forEach(b => { const r = b.dataset.ref; if (r === 'menus') drawMenus(b, false); else if (r === 'keys') drawMenus(b, true); else if (r === 'schemes') drawSchemes(b); else if (r === 'measures') drawMeasures(b); else if (r === 'changes') drawChanges(b); });
  }
  function inspector() {
    const hs = page.querySelectorAll('article h2, article h3');
    let h = current ? '<h2>In this chapter</h2>' : '<h2>The manual</h2>';
    hs.forEach(x => { if (x.closest('.toc')) return; h += '<a class="' + x.tagName.toLowerCase() + '" href="#' + (current ? current.id + '--' : 'cover--') + x.id + '">' + esc(x.textContent) + '</a>'; });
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
    let h = '<article><div class="cover"><img src="img/splash.svg" width="1200" height="750" alt="The Tonkori loading image: a tonkori with its five strings, a piano roll, an audio clip with fades, the layers of a note\'s harmonics, mixer strips, a microphone, the immersive speaker dome with a moving object, a temperature scale and the tree mark, on a dark ground">' +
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
        (ch.art ? '<div class="art"><img src="' + ch.art + '" alt="' + esc(ch.artAlt || '') + '" width="1200" height="300"></div>' : '') +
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
    store.set('tonkori-manual-scheme', name || null); $('#scheme').value = name || '';
    document.querySelectorAll('.sw').forEach(b => b.setAttribute('aria-pressed', String(b.dataset.name === name)));
  }
  $('#scheme').addEventListener('change', e => setScheme(e.target.value));
  { const s = store.get('tonkori-manual-scheme'); if (s) document.documentElement.setAttribute('data-scheme', s); }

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
