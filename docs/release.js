'use strict';
(() => {
  const byId = id => document.getElementById(id);
  const clips = JSON.parse(byId('data').textContent);
  const display = name => ({ VHENG: 'VHENG RC6', x264: 'x264 lossless', 'JPEG XL 9': 'JPEG XL · effort 9' }[name] || name);
  const format = (n, digits = 0) => n.toLocaleString('en-US', { minimumFractionDigits: digits, maximumFractionDigits: digits });

  // Each collection uses the same three codecs. File times are medians over three runs.
  function totals(set) {
    const rows = set[0].rows.map(([name]) => [name, 0, 0, 0]);
    let frames = 0, raw = 0;
    for (const clip of set) {
      frames += clip.frames;
      raw += clip.raw;
      clip.rows.forEach((row, i) => {
        for (let j = 1; j <= 3; ++j) rows[i][j] += row[j];
      });
    }
    return { rows, frames, raw };
  }

  const collection = byId('collection'), input = byId('clip');
  let selected;
  function render() {
    const clip = input.value === 'total' ? null : selected[Number(input.value)];
    const { rows, raw, frames } = clip || totals(selected);
    const facts = clip ? clip.facts : format(selected.length) + ' inputs · ' + format(frames) +
      (collection.value.startsWith('gray') ? ' frames and slices' : ' frames');
    const savings = rows.slice(1).map(([name, bytes]) => {
      const change = (1 - rows[0][1] / bytes) * 100;
      if (!change) return 'same size as ' + display(name);
      return format(Math.abs(change), 2) + (change > 0 ? '% smaller than ' : '% larger than ') + display(name);
    });
    byId('facts').textContent = facts + ' · VHENG ' + savings.join(' · ');
    const body = byId('individual');
    body.replaceChildren();
    for (const [name, bytes, enc, dec] of rows) {
      const row = body.insertRow(), head = document.createElement('th');
      head.scope = 'row';
      head.textContent = display(name);
      row.append(head);
      for (const field of [format(bytes), format(raw / bytes, 2) + '×', format(enc/(clip ? 1 : selected.length), 3), format(dec/(clip ? 1 : selected.length), 3)])
        row.insertCell().textContent = field;
    }
  }
  function populate() {
    const key = collection.value;
    selected = clips.filter(c => c.band === key || (c.group === key && (key !== '8-bit 420' || c.frames < 386)));
    input.replaceChildren(new Option('Collection totals and means', 'total'));
    selected.forEach((c, i) => input.add(new Option(c.name === 'Freiburg' ? 'Freiburg Desk' : c.label, String(i))));
    render();
  }
  collection.addEventListener('change', populate);
  input.addEventListener('change', render);
  populate();
  byId('pick').hidden = false;
  const copy = byId('copy');
  if (navigator.clipboard) {
    copy.hidden = false;
    copy.addEventListener('click', async () => {
      try {
        await navigator.clipboard.writeText(byId('commands').textContent);
        copy.textContent = 'Copied';
      } catch {
        const range = document.createRange();
        range.selectNodeContents(byId('commands'));
        const selection = getSelection();
        selection.removeAllRanges();
        selection.addRange(range);
        copy.textContent = 'Press Ctrl+C';
      }
      setTimeout(() => { copy.textContent = 'Copy commands'; }, 2400);
    });
  }
})();
