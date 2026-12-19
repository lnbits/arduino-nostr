'use strict';
const byId = (id) => document.getElementById(id);
const all = (selector) => [...document.querySelectorAll(selector)];
const menu = byId('menu');
function toggleMenu(open) {
  document.body.classList.toggle('menu-open', open);
  menu.setAttribute('aria-expanded', String(open));
}
menu.onclick = () => toggleMenu(menu.getAttribute('aria-expanded') !== 'true');
document.addEventListener('click', e => {
  if (!menu.contains(e.target) && !byId('nav').contains(e.target)) toggleMenu(false);
});

const root = document.documentElement;
try { root.dataset.theme = localStorage.getItem('nostr-theme') || 'light'; } catch {}
byId('theme').onclick = () => {
  root.dataset.theme = root.dataset.theme === 'dark' ? 'light' : 'dark';
  try { localStorage.setItem('nostr-theme', root.dataset.theme); } catch {}
};

const profilePicker = document.querySelector('.profile');
if (profilePicker) profilePicker.hidden = false;
for (const button of all('[data-profile]')) {
  button.onclick = () => {
    const profile = button.dataset.profile;
    const external = profile === 'psram';
    button.closest('.profile').dataset.selected = profile;
    for (const b of all('[data-profile]')) b.setAttribute('aria-pressed', String(b === button));
    byId('connections').textContent = external ? '3' : '2';
    byId('limit').textContent = external ? '32 KiB' : '8 KiB';
    byId('pool').textContent = external ? '96 KiB' : '8 KiB';
    byId('config').textContent = 'Nostr::Config config(Nostr::Profile::' + (external ? 'Psram' : 'Standard') + ');';
  };
}
for (const button of all('.copy')) {
  button.onclick = async () => {
    const code = button.closest('.snippet, .code').querySelector('code');
    try {
      await navigator.clipboard.writeText(code.textContent);
      button.textContent = 'Copied';
    } catch {
      const range = document.createRange();
      range.selectNodeContents(code);
      const selection = getSelection();
      selection.removeAllRanges();
      selection.addRange(range);
      button.textContent = 'Selected';
    }
    setTimeout(() => { button.textContent = 'Copy'; }, 1800);
  };
}

const dialog = byId('search');
const query = byId('query');
function matches() {
  const terms = query.value.trim().toLowerCase().split(/\s+/);
  const result = sections.filter(item => terms.every(term =>
    (item[0] + ' ' + item[1]).toLowerCase().includes(term)));
  const list = byId('matches');
  list.replaceChildren();
  if (!result.length) list.textContent = 'No matching sections. Try a method or sketch name.';
  for (const [title, group, href] of result) {
    const link = document.createElement('a');
    const section = document.createElement('span');
    section.textContent = group;
    link.append(title, section);
    link.href = href;
    link.onclick = () => { dialog.close(); toggleMenu(false); };
    list.append(link);
  }
}
byId('find').onclick = () => {
  query.value = '';
  matches();
  dialog.showModal();
  query.focus();
};
query.oninput = matches;
dialog.onclick = e => { if (e.target === dialog) dialog.close(); };
document.addEventListener('keydown', e => {
  if (e.key === 'Escape') toggleMenu(false);
  if (!dialog.open && (e.key === '/' || ((e.metaKey || e.ctrlKey) && e.key === 'k'))) {
    e.preventDefault();
    byId('find').click();
  } else if (dialog.open && e.key === 'Enter' && e.target === query) {
    e.preventDefault();
    document.querySelector('#matches a')?.click();
  } else if (dialog.open && (e.key === 'ArrowDown' || e.key === 'ArrowUp')) {
    e.preventDefault();
    const links = [query, ...all('#matches a')];
    const delta = e.key === 'ArrowDown' ? 1 : -1;
    links[(links.indexOf(document.activeElement) + links.length + delta) % links.length].focus();
  }
});
function openHeader() {
  if (location.hash === '#public-header') {
    const detail = byId('public-header')?.nextElementSibling;
    if (detail) detail.open = true;
  }
}
addEventListener('hashchange', openHeader);
openHeader();
const toc = all('aside a');
function position() {
  let active;
  for (const link of toc) {
    const heading = byId(link.hash.slice(1));
    if (heading && heading.getBoundingClientRect().top < 135) active = link;
  }
  for (const link of toc) link.classList.toggle('active', link === active);
}
addEventListener('scroll', position, {passive: true});
position();
