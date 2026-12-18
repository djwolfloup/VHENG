'use strict';
(() => {
  const byId = id => document.getElementById(id);
  const { clips, chart } = JSON.parse(byId('data').textContent);
  const units = ['Total archive size in decimal GB. Smaller is better.',
    'Sum of median encode times. Shorter is better.',
    'Sum of median decode times. Shorter is better.'];
  const display = name => ({ x264: 'x264 lossless', 'JPEG XL 9': 'JPEG XL · effort 9' }[name] || name);
  const tabs = byId('metrics').querySelectorAll('button');
  tabs.forEach((tab, index) => tab.addEventListener('click', () => {
    const series = chart.map(d => d[index]);
    const max = Math.max(...series);
    tabs.forEach(t => t.setAttribute('aria-pressed', String(t === tab)));
    byId('bars').querySelectorAll('.bar').forEach((bar, i) => {
      bar.querySelector('strong').textContent = index ? series[i].toFixed(2) + ' s' : (series[i] / 1e9).toFixed(3) + ' GB';
      bar.querySelector('i span').style.width = series[i] * 100 / max + '%';
    });
    byId('unit').textContent = units[index];
  }));
  byId('metrics').hidden = false;
  const collection = byId('collection'), input = byId('clip');
  function render() {
    const clip = clips[Number(input.value)];
    byId('facts').textContent = clip.facts;
    const body = byId('individual');
    body.replaceChildren();
    for (const [name, bytes, ratio, enc, dec] of clip.rows) {
      const row = body.insertRow(), head = document.createElement('th');
      head.scope = 'row';
      head.textContent = display(name);
      row.append(head);
      for (const field of [bytes.toLocaleString('en-US'), ratio.toFixed(2) + '×', enc.toFixed(3), dec.toFixed(3)])
        row.insertCell().textContent = field;
    }
  }
  function populate() {
    input.replaceChildren();
    clips.forEach((c, i) => {
      if (!collection.value || collection.value === c.group)
        input.add(new Option(c.name + (collection.value ? '' : ' · ' + c.label), String(i)));
    });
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
