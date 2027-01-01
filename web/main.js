const TEXT = {
  pl: {
    other: 'English', title: 'Przenieś kontroler PlayLink na swój sprzęt',
    lead: 'Zagraj na PS4 ze Switchem, Vitą, New 3DS-em, iPhone’em albo Steam Deckiem zamiast telefonu z Androidem. Wskaż oryginalny plik APK gry, a strona złoży z niego gotową paczkę.',
    private: 'Pliki zostają na Twoim komputerze. Wszystko dzieje się w tej karcie przeglądarki.', again: 'Przygotuj jeszcze raz',
    trial: 'Wersja testowa z gałęzi dev. Porty mogą tu nie działać.', below: 'Sposób instalacji znajdziesz na tej stronie.', released: 'Przejdź do wersji wydanej', orXapk: ' Może być też plik XAPK, który ma w sobie APK i OBB.', needApk: 'Brakuje jeszcze pliku APK.', needExtra: 'Brakuje jeszcze pliku OBB.', files: 'Twoje pliki',
    app: 'Wybierz grę', target: 'Na czym chcesz grać?', file: 'Twój plik APK', go: 'Przygotuj paczkę', soon: 'w planach', ready: 'gotowe', untested: 'niesprawdzone',
    drop: 'Wybierz plik APK albo upuść go tutaj', extraFile: 'Twój plik OBB', dropExtra: 'Wybierz plik OBB albo upuść go tutaj', expectedExtra: (name) => `Dane gry z tej samej instalacji: ${name}`, expected: (a) => `Oryginalny, niezmieniony APK „${a.localName}”, wersja ${a.apkVersion}`,
    legal: 'Projekt nieoficjalny, niezwiązany z Sony Interactive Entertainment. Strona nie zawiera grafik, dźwięków ani tekstów z gier. Użyj pliku, do którego masz prawo, i nie udostępniaj gotowej paczki.',
    version: 'Wersja', loading: 'Pobieram narzędzie…', loadingNote: 'Za pierwszym razem to kilkanaście MB.',
    checking: 'Sprawdzam podpis i wersję APK…', working: 'Przygotowuję grafiki, dźwięki i teksty…', of: (a, b) => (a <= b ? `Plik ${a} z ${b}` : `Plik ${a}`),
    done: 'Paczka gotowa', failed: 'Nie udało się przygotować paczki', save: (type, mb) => `Pobierz ${type} (${mb} MB)`,
    how: (device) => `Jak zainstalować na ${device}`,
    needs: {
      switch: 'Potrzebujesz konsoli z Homebrew (np. Atmosphère) i czytnika kart albo innego sposobu na skopiowanie plików.',
      vita: 'Potrzebujesz konsoli z HENkaku albo h-encore i programu VitaShell.',
      ios: 'Potrzebujesz iPhone’a lub iPada z systemem 14 albo nowszym, komputera i Apple ID. Jailbreak nie jest potrzebny.',
      deck: 'Nie potrzebujesz niczego dodatkowego, wystarczy sam Steam Deck.',
      n3ds: 'Potrzebujesz konsoli New Nintendo 3DS, New 3DS XL albo New 2DS XL z Luma3DS i Homebrew Launcherem oraz czytnika kart. Na starszych modelach (3DS, 3DS XL, 2DS) port się nie uruchomi.',
    },
    install: {
      switch: ['Rozpakuj ZIP do głównego katalogu karty SD. Gra trafi do własnego folderu <code>/switch/$FOLDER/</code>. Jeśli masz starszą wersję, usuń plik <code>/switch/$FOLDER.nro</code>; ustawienia w folderze gry zostaną.', 'Otwórz Homebrew Menu, najlepiej przytrzymując R przy uruchamianiu dowolnej gry. Z albumu też działa, ale jest wtedy mniej pamięci.', 'Uruchom „$NAME”.', 'Połącz konsolę i PS4 z tą samą siecią i uruchom grę na PS4.'],
      vita: ['W VitaShell naciśnij SELECT i skopiuj plik VPK na konsolę przez USB albo FTP.', 'Wybierz ten plik w VitaShell i potwierdź instalację. Potem można go usunąć.', 'Uruchom „$NAME” z ekranu głównego.', 'Połącz konsolę i PS4 z tą samą siecią i uruchom grę na PS4.'],
      ios: ['Zainstaluj plik IPA programem Sideloadly, AltStore albo SideStore. Podpisze go Twoim Apple ID.', 'W Ustawieniach → Ogólne → VPN i zarządzanie urządzeniem zaufaj swojemu Apple ID. Od iOS 16 włącz też Tryb dewelopera: Prywatność i ochrona.', 'Przy pierwszym uruchomieniu zezwól na dostęp do sieci lokalnej, bo bez tego aplikacja nie znajdzie PS4.', 'Połącz urządzenie i PS4 z tą samą siecią i uruchom grę na PS4.', 'Z darmowym Apple ID odnawiaj aplikację co 7 dni tym samym programem.'],
      deck: ['Przejdź do trybu pulpitu i rozpakuj ZIP, np. do katalogu domowego.', 'Kliknij program w rozpakowanym folderze prawym przyciskiem i wybierz „Add to Steam” („Dodaj do Steam”). Gdyby się nie uruchamiał, zaznacz w jego właściwościach, że jest wykonywalny.', 'Wróć do trybu gry i uruchom go z biblioteki, z działu „Spoza Steam”.', 'Połącz Steam Decka i PS4 z tą samą siecią i uruchom grę na PS4.'],
      n3ds: ['Rozpakuj ZIP do głównego katalogu karty SD. Gra trafi do folderu <code>/3ds/$FOLDER/</code>.', 'Dźwięk wymaga pliku <code>/3ds/dspfirm.cdc</code>. Jeśli go nie masz, otwórz menu Luma3DS (L + strzałka w dół + SELECT) i w „Miscellaneous options” wybierz „Dump DSP firmware”. Wystarczy to zrobić raz.', 'Otwórz Homebrew Launcher i uruchom „$NAME”.', 'Połącz konsolę i PS4 z tą samą siecią Wi-Fi i uruchom grę na PS4. 3DS łączy się tylko z sieciami 2,4 GHz.'],
    },
  },
  en: {
    other: 'Polski', title: 'Take the PlayLink controller to your own device',
    lead: 'Play on the PS4 with a Switch, a Vita, a New 3DS, an iPhone or a Steam Deck instead of an Android phone. Choose the original APK file of the game and this page turns it into a finished package.',
    private: 'The files stay on your computer. Everything happens in this browser tab.', again: 'Build it again',
    trial: 'Trial version from the dev branch. Ports may not work here.', below: 'You will find how to install it on this page.', released: 'Go to the released version', orXapk: ' An XAPK file, which holds both the APK and the OBB, will do as well.', needApk: 'The APK file is still missing.', needExtra: 'The OBB file is still missing.', files: 'Your files',
    app: 'Choose a game', target: 'What do you want to play on?', file: 'Your APK file', go: 'Build the package', soon: 'planned', ready: 'ready', untested: 'untested',
    drop: 'Choose an APK file or drop it here', extraFile: 'Your OBB file', dropExtra: 'Choose an OBB file or drop it here', expectedExtra: (name) => `Game data from the same installation: ${name}`, expected: (a) => `The original, unmodified “${a.name}” APK, version ${a.apkVersion}`,
    legal: 'Unofficial project, not affiliated with Sony Interactive Entertainment. This page contains no artwork, sound or text from the games. Use a file you have the right to use, and do not share the finished package.',
    version: 'Version', loading: 'Downloading the tool…', loadingNote: 'The first time this is a dozen or so MB.',
    checking: 'Checking the signature and version of the APK…', working: 'Preparing pictures, sounds and texts…', of: (a, b) => (a <= b ? `File ${a} of ${b}` : `File ${a}`),
    done: 'The package is ready', failed: 'The package could not be built', save: (type, mb) => `Download ${type} (${mb} MB)`,
    how: (device) => `How to install it on ${device}`,
    needs: {
      switch: 'You need a console with homebrew (such as Atmosphère) and a card reader or another way to copy files.',
      vita: 'You need a console with HENkaku or h-encore and VitaShell.',
      ios: 'You need an iPhone or iPad with version 14 or newer, a computer and an Apple ID. No jailbreak is needed.',
      deck: 'You need nothing but the Steam Deck itself.',
      n3ds: 'You need a New Nintendo 3DS, New 3DS XL or New 2DS XL with Luma3DS and the Homebrew Launcher, and a card reader. The port does not start on the older models (3DS, 3DS XL, 2DS).',
    },
    install: {
      switch: ['Unpack the ZIP to the root of the SD card. The game gets its own folder, <code>/switch/$FOLDER/</code>. If you have an older version, delete the file <code>/switch/$FOLDER.nro</code>; your settings in the folder of the game stay.', 'Open the Homebrew Menu, ideally by holding R while you start any game. The album works too, but leaves less memory.', 'Start “$NAME”.', 'Connect the console and the PS4 to the same network and start the game on the PS4.'],
      vita: ['Press SELECT in VitaShell and copy the VPK file to the console over USB or FTP.', 'Choose the file in VitaShell and confirm the installation. After that you can delete it.', 'Start “$NAME” from the home screen.', 'Connect the console and the PS4 to the same network and start the game on the PS4.'],
      ios: ['Install the IPA file with Sideloadly, AltStore or SideStore. It signs the file with your Apple ID.', 'Trust your Apple ID in Settings → General → VPN & Device Management. From iOS 16 on, also turn on Developer Mode in Privacy & Security.', 'At the first start allow access to the local network; without it the app cannot find the PS4.', 'Connect the device and the PS4 to the same network and start the game on the PS4.', 'With a free Apple ID, refresh the app every 7 days with the same tool.'],
      deck: ['Switch to Desktop Mode and unpack the ZIP, for example to your home folder.', 'Right-click the program in the new folder and choose “Add to Steam”. If it does not start, mark it as executable in its properties.', 'Return to Gaming Mode and start it from the library, under “Non-Steam”.', 'Connect the Steam Deck and the PS4 to the same network and start the game on the PS4.'],
      n3ds: ['Unpack the ZIP to the root of the SD card. The game gets its own folder, <code>/3ds/$FOLDER/</code>.', 'Sound needs the file <code>/3ds/dspfirm.cdc</code>. If you do not have it, open the Luma3DS menu (L + D-pad down + SELECT) and choose “Dump DSP firmware” in “Miscellaneous options”. Once is enough.', 'Open the Homebrew Launcher and start “$NAME”.', 'Connect the console and the PS4 to the same Wi-Fi network and start the game on the PS4. The 3DS joins 2.4 GHz networks only.'],
    },
  },
};
// Drawn for this page: nothing here comes from the games.
const GAMES = {
  'knowledge-is-power': ['#1f74c9', '<path d="M24 6a13 13 0 0 0-8 23c2 2 3 4 3 6h10c0-2 1-4 3-6A13 13 0 0 0 24 6zM20 41h8"/><path d="M20 20l4 4 4-4M24 24v10"/>'],
  'knowledge-is-power-decades': ['#b23a7f', '<circle cx="24" cy="24" r="18"/><circle cx="24" cy="24" r="6"/><circle class="full" cx="24" cy="24" r="1.8"/><path d="M12 24a12 12 0 0 1 12-12M36 24a12 12 0 0 1-12 12"/>'],
  'hidden-agenda': ['#8a2f3a', '<circle cx="20" cy="20" r="13"/><path d="M30 30l12 12M20 13a7 7 0 0 0-7 7"/>'],
  'ticket-to-ride': ['#23744d', '<path d="M8 32V14h12v18M20 20h14a6 6 0 0 1 6 6v6H8M30 20v-8h6v8M5 32h38"/><circle cx="14" cy="37" r="4"/><circle cx="25" cy="37" r="4"/><circle cx="36" cy="37" r="4"/>'],
  'planet-of-the-apes': ['#a3392c', '<circle cx="24" cy="24" r="18"/><path d="M24 8c2 9 7 14 16 16-9 2-14 7-16 16-2-9-7-14-16-16 9-2 14-7 16-16z"/>'],
  frantics: ['#c4541c', '<path d="M8 8l9 6h14l9-6-2 18-14 14L10 26z"/><circle cx="18" cy="23" r="2.5"/><circle cx="30" cy="23" r="2.5"/><path d="M21 33h6l-3 3z"/>'],
  'thats-you': ['#c98a12', '<rect x="9" y="6" width="30" height="36" rx="3"/><path d="M9 33h30"/><circle cx="24" cy="17" r="5"/><path d="M14 33c1-6 5-8 10-8s9 2 10 8"/>'],
  wordhunters: ['#2434a0', '<circle cx="20" cy="20" r="14"/><path d="M30 30l12 12M13 15l3.5 10 3.5-8 3.5 8L27 15"/>'],
  chimparty: ['#1f7f9c', '<circle cx="24" cy="24" r="13"/><circle cx="8" cy="24" r="4"/><circle cx="40" cy="24" r="4"/><path d="M19 20v.1M29 20v.1M17 28c4 5 10 5 14 0"/>'],
  'melbits-world': ['#d94fb8', '<path d="M12 38V22a12 12 0 0 1 24 0v16z"/><path d="M15 13 11 5M33 13l4-8M19 22v.1M29 22v.1M18 28c3 4 9 4 12 0"/>'],
  erica: ['#3b4a7a', '<rect x="12" y="4" width="20" height="34" rx="4"/><path d="M22 24c-6 0-5-6 0-7s5-7-1-7M22 24l8 18M22 24l14 8"/>'],
  uno: ['#c3261f', '<rect x="13" y="6" width="22" height="36" rx="4" transform="rotate(10 24 24)"/><ellipse cx="24" cy="24" rx="7" ry="13" transform="rotate(35 24 24)"/><path d="M22 20v6a2 2 0 0 0 4 0v-6"/>'],
};
const OTHER = ['#4a5a86', '<rect x="8" y="14" width="32" height="20" rx="8"/><path d="M16 20v8M12 24h8M31 24v.1M36 24v.1"/>'];
const SHAPES = {
  switch: '<rect x="4" y="10" width="64" height="28" rx="7"/><path d="M18 10v28M54 10v28M11 18v.1M11 27v5M61 30v.1M61 16v5"/>',
  vita: '<rect x="4" y="11" width="64" height="27" rx="13"/><rect x="20" y="15" width="32" height="19" rx="2"/><path d="M12 21v7M9 24.500h6M60 21v.1M60 28v.1"/>',
  ios: '<rect x="25" y="4" width="22" height="40" rx="5"/><path d="M33 9h6"/>',
  deck: '<path d="M12 10h48c5 0 8 3 8 8l-2 13c-1 5-4 7-8 7H14c-4 0-7-2-8-7L4 18c0-5 3-8 8-8z"/><rect x="21" y="15" width="30" height="18" rx="2"/><path d="M13 18v.1M59 18v.1M11 28h5M56 28h5"/>',
  n3ds: '<rect x="14" y="3" width="44" height="20" rx="3"/><rect x="22" y="7" width="28" height="12" rx="1"/><rect x="14" y="25" width="44" height="20" rx="3"/><rect x="26" y="28" width="20" height="13" rx="1"/><path d="M20 31v.1M20 38v.1M52 31v.1M52 38v.1"/>',
};
const picture = (d, box) => `<svg viewBox="0 0 ${box}" aria-hidden="true">${d}</svg>`;
const look = (id) => GAMES[id] ?? OTHER;
const DEVICES = { switch: 'Nintendo Switch', vita: 'PS Vita', ios: 'iPhone / iPad', deck: 'Steam Deck', n3ds: 'New Nintendo 3DS' };

const $ = (id) => document.getElementById(id);
let language = navigator.language.startsWith('pl') ? 'pl' : 'en';
let site, file, extra, worker, link;
let state = null;       // what the status area shows: {kind, ...}

const size = (f) => `${f.name} (${Math.round(f.size / 1e6)} MB)`;
const app = () => site.apps.find((a) => a.id === new FormData($('form')).get('app')) ?? site.apps[0];
const needsExtra = (a) => Boolean(a.extra) && !/\.xapk$/i.test(file?.name ?? '');      // an XAPK has it inside
const target = () => new FormData($('form')).get('target');

// Text goes in as text; only the drawings above are markup.
function choice(name, value, drawing, title, note, { checked = false, disabled = false, state = '' } = {}) {
  const make = (tag, props, ...inside) => { const e = Object.assign(document.createElement(tag), props); e.append(...inside); return e; };
  const input = make('input', { type: 'radio', name, value, checked, disabled });
  if (name === 'target') {
    const label = make('label', { innerHTML: drawing });
    label.prepend(input);
    label.append(make('b', {}, title), make('small', { className: state }, note));
    return label;
  }
  const label = make('label', {}, input, make('span', { className: 'art', innerHTML: drawing }), make('span', { className: 'words' }, make('strong', {}, title), make('small', {}, note)));
  label.style.setProperty('--game', look(value)[0]);
  return label;
}

function draw() {
  const t = TEXT[language];
  document.documentElement.lang = language;
  for (const e of document.querySelectorAll('[data-t]')) e.textContent = t[e.dataset.t];
  $('language').textContent = t.other;
  $('language').lang = language === 'pl' ? 'en' : 'pl';
  $('chosen').textContent = file ? size(file) : t.drop;
  $('chosen-extra').textContent = extra ? size(extra) : t.dropExtra;
  $('drop').classList.toggle('has', Boolean(file));
  $('extra-field').classList.toggle('has', Boolean(extra));
  let missing = '';
  if (site) {
    const chosen = app(), device = target();
    $('version').textContent = chosen.version;
    if (site.branch && site.branch !== 'main') {
      $('trial').hidden = false;
      $('build').textContent = `(${[site.commit, site.date].filter(Boolean).join(', ')})`;
    }
    const focus = document.activeElement?.type === 'radio' ? document.activeElement.name : null;
    $('apps').replaceChildren(...site.apps.map((a) => choice('app', a.id, picture(look(a.id)[1], '48 48'), a.name, a.localName, { checked: a === chosen })));
    const usable = Object.keys(chosen.targets).filter((k) => chosen.targets[k]);
    const current = usable.includes(device) ? device : usable[0];
    $('targets').replaceChildren(...Object.keys(chosen.targets).map((k) =>
      choice('target', k, picture(SHAPES[k] ?? SHAPES.ios, '72 48'), DEVICES[k] ?? k, usable.includes(k) ? t[chosen.targets[k].status] : t.soon,
        { checked: k === current, disabled: !usable.includes(k), state: chosen.targets[k]?.status })));
    if (focus) document.querySelector(`input[name=${focus}]:checked`)?.focus();       // the arrow keys go on from here
    document.body.style.setProperty('--game', look(chosen.id)[0]);
    $('art').innerHTML = picture(look(chosen.id)[1], '48 48');
    $('ticket-app').textContent = language === 'pl' ? chosen.localName : chosen.name;
    $('ticket-target').textContent = `${DEVICES[current] ?? current}, ${chosen.targets[current].output.toUpperCase()}`;
    $('expected').textContent = `${t.expected(chosen)}.${chosen.extra ? t.orXapk : ''}`;
    $('files').textContent = chosen.extra ? t.files : t.file;
    $('extra-field').hidden = !needsExtra(chosen);           // some games keep their data in a second file
    if (chosen.extra) $('expected-extra').textContent = t.expectedExtra(chosen.extra.name);
    $('install').hidden = false;                       // from the start, so that nobody makes a package without use for it
    $('how').textContent = t.how(DEVICES[current] ?? current);
    $('needs').textContent = t.needs[current] ?? '';
    const folder = chosen.program ?? chosen.id;
    $('steps').innerHTML = (t.install[current] ?? []).map((s) => `<li><span>${s.replaceAll('$NAME', chosen.name).replaceAll('$FOLDER', folder)}</span></li>`).join('');
    missing = !file ? t.needApk : needsExtra(chosen) && !extra ? t.needExtra : '';
  }
  $('missing').textContent = missing;
  $('go').disabled = !site || Boolean(missing) || Boolean(worker);
  $('go').hidden = Boolean(worker) || state?.kind === 'done';
  $('go').textContent = state?.kind === 'failed' ? t.again : t.go;
  $('status').hidden = !state;
  if (!state) return;
  const { kind } = state;
  $('status').className = kind === 'failed' ? 'bad' : '';
  $('message').textContent = t[kind];
  $('progress').hidden = kind === 'done' || kind === 'failed';
  if (kind === 'working') $('progress').value = Math.min(1, state.count / state.steps); else $('progress').removeAttribute('value');
  $('detail').textContent = kind === 'done' ? t.below : kind === 'working' ? t.of(state.count, state.steps) : kind === 'loading' ? t.loadingNote : state.error ?? '';
  $('download').hidden = kind !== 'done';
  if (kind === 'done') {
    $('download').href = link;
    $('download').download = state.name;
    $('download').textContent = t.save(state.output.toUpperCase(), Math.ceil(state.size / 1e6));
  }
}

function show(next) { state = next; draw(); }

function finish(next) {
  worker?.terminate();
  worker = null;
  show(next);
}

function choose(picked) {
  if (!picked || worker) return;
  if (/\.obb$/i.test(picked.name)) extra = picked; else file = picked;
  show(null);
}

$('language').addEventListener('click', () => { language = language === 'pl' ? 'en' : 'pl'; draw(); });
for (const id of ['apk', 'extra']) $(id).addEventListener('change', (e) => choose(e.target.files[0]));
$('form').addEventListener('change', (e) => {
  if (e.target.type !== 'radio') return;
  if (!worker) state = null;           // what was made before belongs to another choice
  if (e.target.name === 'app') {       // and so do the files; the device stays
    file = extra = undefined;
    for (const id of ['apk', 'extra']) $(id).value = '';
  }
  draw();
});
for (const type of ['dragover', 'dragleave', 'drop']) {
  document.addEventListener(type, (e) => {
    e.preventDefault();         // a file dropped beside the field must not replace the page
    for (const id of ['drop', 'extra-field']) $(id).classList.toggle('over', type === 'dragover');
    if (type === 'drop') for (const f of e.dataTransfer.files) choose(f);
  });
}
$('form').addEventListener('submit', (e) => {
  e.preventDefault();
  if (worker || !file || (needsExtra(app()) && !extra)) return;
  const chosen = app(), device = target(), { output } = chosen.targets[device];
  if (link) URL.revokeObjectURL(link);
  link = null;
  worker = new Worker(`worker.js?v=${site.commit ?? ''}`, { type: 'module' });
  worker.onerror = (x) => finish({ kind: 'failed', error: x.message ?? '' });
  worker.onmessage = ({ data }) => {
    if (data.kind === 'done') {
      link = URL.createObjectURL(data.zip);
      finish({ kind: 'done', size: data.zip.size, target: device, output, app: chosen.name, name: `${chosen.id}-${device}-${chosen.version}.${output}` });
    } else if (data.kind === 'failed') finish(data);
    else show({ ...data, steps: chosen.targets[device].steps ?? chosen.steps });
  };
  worker.postMessage({ app: chosen, target: device, file, extra: chosen.extra ? extra : undefined, stamp: site.commit ?? '' });
  show({ kind: 'loading' });
});

draw();
try {
  const answer = await fetch('apps.json', { cache: 'no-cache' });
  if (!answer.ok) throw new Error(`apps.json: ${answer.status}`);
  site = await answer.json();
  draw();
} catch (error) {
  show({ kind: 'failed', error: String(error) });
}
