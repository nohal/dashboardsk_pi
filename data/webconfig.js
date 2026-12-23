// Controls of the Android configuration page specific to DashboardSK, see
// opencpn-libs/webconfig/README.md. The form comes from src/dskwebconfig.cpp.
'use strict';
(() => {
  const W = webconfig;
  const t = (key) => W.data.strings[key];
  const SRC = 'SRC:';
  const MODES = ['any', 'lockfirst', 'lockpersist'];
  const SHOWN = 100; // Paths listed at once

  // All the Signal K paths with data as { path, sources }, own vessel first
  let known;
  const paths = () => {
    if (known) return known;
    known = [];
    const walk = (node, path) => {
      if (!node || typeof node !== 'object' || Array.isArray(node)) return;
      const names = Object.keys(node);
      const sources = names.filter((n) => n.startsWith(SRC)).map((n) => n.slice(SRC.length));
      if (sources.length || 'value' in node) known.push({ path, sources });
      for (const n of names) {
        if (!n.startsWith(SRC) && !['value', 'source', 'timestamp', 'meta'].includes(n)) {
          walk(node[n], path ? `${path}.${n}` : n);
        }
      }
    };
    walk(W.data.sk, '');
    const own = `vessels.${W.data.self}.`;
    for (const p of known) {
      p.own = p.path.startsWith(own);
      p.name = p.own ? p.path.slice(own.length) : p.path;
    }
    known.sort((a, b) => b.own - a.own || a.name.localeCompare(b.name));
    return known;
  };

  const chooseSource = ({ path, name, sources }, done) => {
    const pick = (label, suffix) => W.el('button', { className: 'wide',
      onclick: () => { d.close(); done(path + suffix); } }, label);
    const d = W.dialog(name, [W.el('div', { className: 'dim' }, t('source')),
      ...sources.map((s) => pick(s, `.${SRC}${s}`)),
      ...MODES.map((m) => pick(t(m), `.${SRC}${m}`))], [[W.t('Cancel'), '']]);
  };

  W.types.sk_key = (f, item, change) => {
    const input = W.el('input', { type: 'text', value: item[f.key] ?? '', autocapitalize: 'off',
      spellcheck: false, oninput: () => change(input.value) });
    const select = () => {
      const results = W.el('div');
      const search = W.el('input', { type: 'text', placeholder: t('search'), autocapitalize: 'off',
        spellcheck: false, 'aria-label': t('search'), oninput: () => show() });
      const show = () => {
        const words = search.value.toLowerCase().split(/\s+/);
        const found = paths().filter((p) => words.every((w) => p.path.toLowerCase().includes(w)));
        results.replaceChildren(...found.slice(0, SHOWN).map((p) => W.el('button',
          { className: 'wide open', onclick: () => {
            d.close();
            const done = (v) => { input.value = v; change(v); };
            if (p.sources.length) chooseSource(p, done); else done(p.path);
          } }, W.el('div', {}, p.name), p.own ? W.el('div', { className: 'dim' }, t('own')) : null)));
        if (!found.length || found.length > SHOWN) {
          results.append(W.el('p', { className: 'dim' }, t(found.length ? 'more' : 'empty')));
        }
      };
      const d = W.dialog(f.label, [search, results], [[W.t('Cancel'), '']]);
      show();
    };
    return [input, W.el('button', { onclick: select }, t('select'))];
  };

  // Zones are stored as "lower,upper,state;..."
  W.types.zones = (f, item, change) => {
    const zones = String(item[f.key] || '').split(';').filter(Boolean).map((z) => z.split(','));
    const store = () => change(zones.map(([lower, upper, state]) =>
      `${Number(lower).toFixed(1)},${Number(upper).toFixed(1)},${state}`).join(';'));
    const limit = (z, i, label) => W.el('input', { type: 'number', step: 'any', value: z[i],
      'aria-label': label, placeholder: label, onchange: (e) => {
        z[i] = Number(e.target.value) || 0;
        if (Number(z[0]) > Number(z[1])) z[1 - i] = z[i];
        store();
        W.refresh();
      } });
    return W.el('div', { style: 'flex: 1; min-width: 0' }, zones.map((z, n) => {
      const state = W.el('select', { 'aria-label': t('state'),
        onchange: () => { z[2] = state.value; store(); } },
      W.data.states.map((s) => W.el('option', { value: s.value }, s.label)));
      state.value = z[2];
      return W.el('div', { style: 'display: flex; flex-wrap: wrap; gap: 6px; margin-bottom: 10px' },
        W.el('div', { style: 'display: flex; gap: 6px; flex: 1 1 200px' },
          limit(z, 0, t('lower')), limit(z, 1, t('upper'))),
        W.el('div', { style: 'display: flex; gap: 6px; flex: 1 1 170px' }, state,
          W.el('button', { className: 'danger', 'aria-label': W.t('Delete'),
            onclick: () => { zones.splice(n, 1); store(); W.refresh(); } }, '✕')));
    }), W.el('button', { onclick: () => {
      const from = zones.length ? zones[zones.length - 1][1] : 0;
      zones.push([from, from, 'normal']);
      store();
      W.refresh();
    } }, t('add')));
  };

  W.types.svg_skin = (f, item, change) => {
    const s = W.el('select', { onchange: () => { change(s.value); W.refresh(); } },
      Object.keys(W.data.skins).map((n) => W.el('option', { value: n }, n)));
    s.value = item[f.key];
    return s;
  };

  // What can be set depends on the skin
  W.fieldsFor = (fields, item) => (item.class === 'SvgInstrument' && W.data.skins[item.svg_file]) || fields;
})();
