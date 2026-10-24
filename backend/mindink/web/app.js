'use strict';
const $ = id => document.getElementById(id);
let token = sessionStorage.getItem('mindink-admin') || '';
const fragment = new URLSearchParams(location.hash.slice(1));
if (fragment.get('code')) { token = fragment.get('code'); history.replaceState(null, '', location.pathname); }
let poll = null;
const jobs = new Map();
function errorText(e) { return e.message || 'Не вдалося виконати запит.'; }
async function api(path, options = {}) {
  const response = await fetch('/manage/' + path, {...options, headers: {'X-Admin-Key': token, ...(options.headers || {})}});
  const result = await response.json();
  if (!response.ok) {
    if (response.status === 401) logout();
    throw new Error(typeof result.detail === 'string' ? result.detail : 'Не вдалося виконати запит.');
  }
  return result;
}
const json = value => ({method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify(value)});
function result(id, text, failed = false) { $(id).textContent = text; $(id).classList.toggle('error', failed); }
async function busy(button, fn) {
  button.disabled = true;
  try { await fn(); } finally { button.disabled = false; }
}
async function refresh(fill = false) {
  const status = await api('status');
  $('login').hidden = true; $('dashboard').hidden = false;
  $('status-text').textContent = status.running ? 'Працює у фоні' : status.configured ? 'Бекенд запускається…' : 'Потрібен ключ Gemini';
  $('status-dot').classList.toggle('running', status.running);
  $('retry-failed').hidden = status.queue.failed === 0;
  $('queue-text').textContent = `У черзі: ${status.queue.pending} · З помилкою: ${status.queue.failed}`;
  $('vault-path').textContent = 'Папка на Pi: ' + status.vault;
  if (fill) {
    $('vault-folder').value = status.settings.vault_folder;
    $('gemini-model').value = status.settings.gemini_model;
    $('embedding-model').value = status.settings.embedding_model;
    $('distance').value = status.settings.rag_max_distance;
    $('gemini-key').placeholder = status.configured ? 'Ключ збережено. Вставте новий лише для заміни.' : 'Вставте ключ із Google AI Studio';
  }
}
async function login() {
  try {
    await refresh(true); sessionStorage.setItem('mindink-admin', token); result('global-error', '');
    if (!poll) poll = setInterval(() => refresh().catch(e => result('global-error', errorText(e), true)), 10000);
  } catch (e) { result('global-error', errorText(e), true); }
}
function logout() {
  token = ''; sessionStorage.removeItem('mindink-admin'); clearInterval(poll); poll = null;
  for (const timer of jobs.values()) clearInterval(timer);
  jobs.clear(); $('dashboard').hidden = true; $('login').hidden = false;
  $('admin-key').value = ''; $('gemini-key').value = ''; $('device-key-value').textContent = ''; $('device-key-value').hidden = true;
}
function config() {
  return {gemini_api_key: $('gemini-key').value.trim(), gemini_model: $('gemini-model').value.trim(),
    embedding_model: $('embedding-model').value.trim(), vault_folder: $('vault-folder').value.trim(), rag_max_distance: Number($('distance').value)};
}
$('login-form').addEventListener('submit', e => { e.preventDefault(); token = $('admin-key').value.trim(); busy(e.submitter, login); });
$('logout').addEventListener('click', logout);
$('refresh').addEventListener('click', () => refresh().catch(e => result('global-error', errorText(e), true)));
$('show-key').addEventListener('click', () => { const visible = $('gemini-key').type === 'password'; $('gemini-key').type = visible ? 'text' : 'password'; $('show-key').textContent = visible ? 'Сховати' : 'Показати'; });
$('settings-form').addEventListener('submit', e => {
  e.preventDefault(); busy(e.submitter, async () => {
    result('settings-result', 'Зберігаємо налаштування…');
    try { await api('settings', json(config())); $('gemini-key').value = ''; result('settings-result', 'Збережено. Бекенд запускається автоматично.'); await refresh(true); }
    catch(e) { result('settings-result', errorText(e), true); }
  });
});
$('check').addEventListener('click', e => busy(e.currentTarget, async () => {
  result('settings-result', 'Перевіряємо Gemini та пошук…');
  const {gemini_api_key, gemini_model, embedding_model} = config();
  try { const r = await api('check', json({gemini_api_key, gemini_model, embedding_model})); result('settings-result', r.message); }
  catch(e) { result('settings-result', errorText(e), true); }
}));
$('retry-failed').addEventListener('click', e => busy(e.currentTarget, async () => {
  try { const r = await api('retry-failed', {method:'POST'}); result('global-error', 'Повернуто до черги: ' + r.count); await refresh(); }
  catch(e) { result('global-error', errorText(e), true); }
}));
$('device-key').addEventListener('click', async () => {
  try { const r = await api('device-key'); $('device-key-value').textContent = r.api_key; $('device-key-value').hidden = false; }
  catch(e) { result('global-error', errorText(e), true); }
});
function showJob(id, value) {
  result(id, value.response || (value.status === 'saved' ? `Збережено: ${value.title}\nПапка: ${value.folder || 'основна'}` : 'Обробляємо…'));
}
function trackJob(id, value) {
  if (value.status !== 'queued') return showJob(id, value);
  result(id, `У черзі. Завдання: ${value.job_id}\nОбробка продовжиться у фоні. Не завантажуйте запис повторно.`);
  if (jobs.has(id)) clearInterval(jobs.get(id));
  let attempts = 0;
  const timer = setInterval(async () => {
    try {
      const job = await api('jobs/' + value.job_id);
      if (job.status === 'done') { clearInterval(timer); jobs.delete(id); showJob(id, job.result); }
      else if (job.status === 'failed') { clearInterval(timer); jobs.delete(id); result(id, 'Не вдалося обробити. Запис залишився на Pi. Перевірте Gemini та мережу.', true); }
      else if (++attempts >= 120) { clearInterval(timer); jobs.delete(id); result(id, `Завдання ${value.job_id} ще в черзі. Обробка продовжується у фоні.`); }
    } catch(e) { clearInterval(timer); jobs.delete(id); result(id, errorText(e), true); }
  }, 5000);
  jobs.set(id, timer);
}
$('note-form').addEventListener('submit', e => {
  e.preventDefault(); busy(e.submitter, async () => {
    const file = $('audio').files[0];
    if (!file || file.size > 2*1024*1024) return result('note-result', 'Оберіть WAV до 2 MiB.', true);
    const form = new FormData(); form.append('audio', file);
    result('note-result', 'Розпізнаємо й зберігаємо…');
    try { trackJob('note-result', await api('voice-note', {method:'POST', body:form})); }
    catch(e) { result('note-result', errorText(e), true); }
  });
});
$('query-form').addEventListener('submit', e => {
  e.preventDefault(); busy(e.submitter, async () => {
    result('query-result', 'Шукаємо відповідь…');
    try { trackJob('query-result', await api('query', json({text:$('question').value.trim()}))); }
    catch(e) { result('query-result', errorText(e), true); }
  });
});
if (token) login();
