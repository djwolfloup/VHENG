'use strict';
(() => {
  const byId = id => document.getElementById(id);
  const clips = JSON.parse(byId('data').textContent);
  const video = clips.filter(c => c.group !== '16-bit grayscale');
  const display = name => ({ x264: 'x264 lossless', 'JPEG XL 9': 'JPEG XL · effort 9' }[name] || name);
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

  const chart = totals(video).rows;
  const titles = ['Combined archive size', 'Total encode time', 'Total decode time'];
  const units = ['Total archive size in decimal GB. Smaller is better.',
    'Sum of median encode times. Shorter is better.',
    'Sum of median decode times. Shorter is better.'];
  const tabs = byId('metrics').querySelectorAll('button');
  tabs.forEach((tab, index) => tab.addEventListener('click', () => {
    const series = chart.map(row => row[index + 1]);
    const max = Math.max(...series);
    tabs.forEach(t => t.setAttribute('aria-pressed', String(t === tab)));
    byId('chart-title').textContent = titles[index];
    byId('bars').querySelectorAll('.bar').forEach((bar, i) => {
      bar.querySelector('strong').textContent = index ? format(series[i], 2) + ' s' : format(series[i] / 1e9, 3) + ' GB';
      bar.querySelector('i span').style.width = series[i] * 100 / max + '%';
    });
    byId('unit').textContent = units[index];
  }));
  byId('metrics').hidden = false;

  const collection = byId('collection'), input = byId('clip');
  let selected;
  function render() {
    const clip = input.value === 'total' ? null : selected[Number(input.value)];
    const { rows, raw, frames } = clip || totals(selected);
    const facts = clip ? clip.facts : format(selected.length) + ' inputs · ' + format(frames) +
      (collection.value === '16-bit grayscale' ? ' frames and slices' : ' frames');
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
      for (const field of [format(bytes), format(raw / bytes, 2) + '×', format(enc, 3), format(dec, 3)])
        row.insertCell().textContent = field;
    }
  }
  function populate() {
    const key = collection.value;
    selected = key === 'video' ? video : key === 'small' ? video.filter(c => c.group !== '8K') : clips.filter(c => c.group === key);
    input.replaceChildren(new Option('Combined results', 'total'));
    selected.forEach((c, i) => input.add(new Option(c.name === 'Freiburg' ? 'Freiburg Desk' : c.name, String(i))));
    render();
  }
  collection.addEventListener('change', populate);
  input.addEventListener('change', render);
  populate();
  byId('pick').hidden = false;
  document.querySelectorAll('[data-set]').forEach(link => {
    link.href = '#results';
    link.addEventListener('click', () => {
      collection.value = link.dataset.set;
      populate();
      input.focus({ preventScroll: true });
    });
  });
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
