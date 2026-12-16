// app.js - wires the page to the simulator and draws the results.
(function () {
  const PRESETS = {
    sample: [
      '2 4 3 2 4',
      '15 5 3',
      '6',
      'A 1 101 3 ACUTE 30 12',
      'A 2 102 1 RESUS 999 20',
      'A 4 103 4 FAST 20 8',
      'D 7 101 5',
      'A 10 104 2 ACUTE 45 15',
      'L 25 103',
    ].join('\n'),
    rules: [
      '1 1 2 1 2',
      '5 2 3',
      '5',
      'A 1 201 3 FAST 4 6',
      'A 2 202 1 RESUS 999 10',
      'A 3 203 2 RESUS 999 8',
      'A 4 204 1 RESUS 999 5',
      'A 6 205 3 FAST 3 4',
    ].join('\n'),
    empty: [
      '# bays: RESUS ACUTE FAST  nurses  physicians',
      '2 4 3 2 4',
      '# escalation threshold, break interval, break duration',
      '15 5 3',
      '# how many events follow',
      '3',
      'A 1 101 3 ACUTE 30 12',
      'A 2 102 1 RESUS 999 20',
      'D 7 101 5',
    ].join('\n'),
  };

  const input = document.getElementById('input-text');
  const runButton = document.getElementById('run');
  const errorBox = document.getElementById('error');
  const results = document.getElementById('results');
  const hint = document.getElementById('hint');

  document.querySelectorAll('[data-preset]').forEach((button) => {
    button.addEventListener('click', () => {
      input.value = PRESETS[button.dataset.preset] || '';
      run();
    });
  });

  runButton.addEventListener('click', run);

  function run() {
    errorBox.hidden = true;
    runButton.disabled = true;
    try {
      const result = window.simulate(input.value, true);
      render(result);
      hint.textContent = `${result.minutes} minutes simulated.`;
    } catch (error) {
      results.hidden = true;
      errorBox.hidden = false;
      errorBox.textContent = 'Could not run this input: ' + error.message;
    } finally {
      runButton.disabled = false;
    }
  }

  function render(result) {
    const k = result.kpis;
    results.hidden = false;

    const stats = [
      { label: 'Patients', value: String(k.total), unit: '' },
      { label: 'Discharged', value: String(k.discharged), unit: '' },
      { label: 'Left without being seen', value: String(k.lwbs), unit: '', alert: k.lwbs > 0 },
      { label: 'Average wait', value: k.averageWait.toFixed(1), unit: 'min' },
      { label: 'Average service', value: k.averageService.toFixed(1), unit: 'min' },
      { label: 'Escalated', value: String(k.escalated), unit: '' },
    ];
    document.getElementById('stat-row').innerHTML = stats
      .map((stat) => `
        <div class="stat${stat.alert ? ' alert' : ''}">
          <p class="label">${stat.label}</p>
          <p class="value">${stat.value}${stat.unit ? `<small> ${stat.unit}</small>` : ''}</p>
        </div>`)
      .join('');

    renderBayChart(k);
    renderEsiChart(result.records);
    renderPatients(result.records);
    renderSteps(result.snapshots);
    document.getElementById('raw-output').textContent = result.records.concat([''], result.summary).join('\n');
    document.getElementById('log-count').textContent = `${result.snapshots.length} minutes, newest at the bottom.`;
  }

  function renderBayChart(k) {
    const rows = k.bayPercents.map((row) => ({
      zone: row.zone,
      percent: row.percent,
      detail: `${row.occupied}/${row.bays} bays`,
    }));
    rows.push({ zone: 'ALL', percent: Number(k.overall.toFixed(1)), detail: '' });
    document.getElementById('bay-chart').innerHTML = rows
      .map((row) => `
        <div class="bar-row" title="${row.detail}">
          <span class="zone">${row.zone}</span>
          <span class="track"><span class="fill" style="width:${Math.min(100, row.percent)}%"></span></span>
          <span class="pct">${row.percent.toFixed(1)}%</span>
        </div>`)
      .join('');
  }

  function renderEsiChart(records) {
    const perEsi = [1, 2, 3, 4, 5].map((esi) => ({ esi, total: 0, lwbs: 0 }));
    records.forEach((line) => {
      const parts = line.split(' ');
      const row = perEsi[Number(parts[2]) - 1];
      if (!row) return;
      row.total += 1;
      if (parts[6] === 'Left_LWBS') row.lwbs += 1;
    });
    const max = Math.max(1, ...perEsi.map((row) => row.total));
    const columns = perEsi.map((row) => {
      const height = row.total ? Math.max(6, Math.round((row.total / max) * 100)) : 0;
      const lwbsShare = row.total ? Math.round((row.lwbs / row.total) * 100) : 0;
      return `
        <div class="esi-col">
          <span class="num">${row.total}</span>
          <span class="stack" style="height:${height}%" title="${row.total} patient(s), ${row.lwbs} left without being seen">
            <span class="lwbs" style="height:${lwbsShare}%"></span>
            <span class="discharged" style="height:${100 - lwbsShare}%"></span>
          </span>
          <span class="cap">ESI ${row.esi}</span>
        </div>`;
    });
    document.getElementById('esi-chart').innerHTML = columns.join('') +
      `<div class="legend"><span><i style="background:var(--accent)"></i>treated</span>` +
      `<span><i style="background:var(--alert)"></i>left without being seen</span></div>`;
  }

  function renderPatients(records) {
    const rows = records.map((line) => {
      const [dt, pid, esi, at, wt, st, status] = line.split(' ');
      const cls = status === 'Left_LWBS' ? ' class="status-lwbs"' : '';
      return `<tr><td>${dt}</td><td>${pid}</td><td>${esi}</td><td>${at}</td><td>${wt}</td><td>${st}</td><td${cls}>${status}</td></tr>`;
    });
    document.querySelector('#patients tbody').innerHTML = rows.join('');
  }

  function renderSteps(snapshots) {
    const html = snapshots.map((snap) => {
      const prefix = String(snap.minute) + ' ';
      const lines = snap.lines.length
        ? snap.lines.map((line) => (line.startsWith(prefix) ? line.slice(prefix.length) : line)).join('\n')
        : '<span class="muted">nothing happened</span>';
      const cls = snap.lines.length ? 'step has-events' : 'step';
      return `<div class="${cls}"><span class="minute">${snap.minute}</span><span class="lines">${lines}</span></div>`;
    });
    const log = document.getElementById('step-log');
    log.innerHTML = html.join('');
    log.scrollTop = 0;
  }

  input.value = PRESETS.sample;
  run();
})();
