const TEXT = {
  pl: {
    other: 'English', title: 'Zrób port z własnego pliku APK',
    lead: 'Wybierz aplikację PlayLink i wskaż jej oryginalny plik APK. Strona złoży z niego paczkę na Twoją konsolę. Plik zostaje na Twoim komputerze: wszystko dzieje się w tej karcie przeglądarki.',
    app: 'Aplikacja', target: 'Urządzenie', file: 'Twój plik APK', go: 'Przygotuj paczkę', soon: 'w planach', ready: 'gotowe', untested: 'pierwsza wersja, niesprawdzona',
    drop: 'Wybierz plik APK albo upuść go tutaj', extraFile: 'Twój plik OBB', dropExtra: 'Wybierz plik OBB albo upuść go tutaj', expectedExtra: (name) => `Dane gry z tej samej instalacji: ${name}`, expected: (a) => `Oryginalny, niezmieniony APK „${a.localName}”, wersja ${a.apkVersion}`,
    legal: 'Projekt nieoficjalny, niezwiązany z Sony Interactive Entertainment. Strona nie zawiera grafik, dźwięków ani tekstów z gier. Użyj pliku, do którego masz prawo, i nie udostępniaj gotowej paczki.',
    version: 'Wersja', loading: 'Pobieram narzędzie…', loadingNote: 'Za pierwszym razem to kilkanaście MB.',
    checking: 'Sprawdzam podpis i wersję APK…', working: 'Przygotowuję grafiki, dźwięki i teksty…', of: (a, b) => `Plik ${a} z ${b}`,
    done: 'Paczka gotowa', failed: 'Nie udało się przygotować paczki', save: (type, mb) => `Pobierz ${type} (${mb} MB)`,
    install: { switch: ['Rozpakuj ZIP do głównego katalogu karty SD. Pliki trafią do <code>/switch/</code>.', 'Uruchom „$NAME” z Homebrew Menu.', 'Połącz konsolę i PS4 z tą samą siecią i uruchom grę na PS4.'],
      vita: ['Skopiuj plik VPK na konsolę z HENkaku lub h-encore i zainstaluj go w VitaShell.', 'Uruchom „$NAME” z ekranu głównego.', 'Połącz konsolę i PS4 z tą samą siecią i uruchom grę na PS4.'],
      ios: ['Zainstaluj plik IPA programem do sideloadu, np. Sideloadly, AltStore albo SideStore. Podpisze go Twoim Apple ID. Potrzebny jest iOS lub iPadOS 14 albo nowszy.', 'Z darmowym Apple ID aplikację trzeba odnawiać co 7 dni. Na iOS 16 i nowszym włącz też Tryb dewelopera: Ustawienia → Prywatność i ochrona.', 'Przy pierwszym uruchomieniu zezwól na dostęp do sieci lokalnej, bo bez tego aplikacja nie połączy się z PS4.', 'Połącz urządzenie i PS4 z tą samą siecią i uruchom grę na PS4.'],
      deck: ['W trybie pulpitu rozpakuj ZIP, np. do katalogu domowego.', 'Kliknij program w rozpakowanym folderze prawym przyciskiem i wybierz „Add to Steam” („Dodaj do Steam”). Gdyby się nie uruchamiał, zaznacz w jego właściwościach, że jest wykonywalny.', 'Wróć do trybu gry i uruchom go z biblioteki, z działu „Spoza Steam”.', 'Połącz Steam Decka i PS4 z tą samą siecią i uruchom grę na PS4.'] },
  },
  en: {
    other: 'Polski', title: 'Build a port from your own APK',
    lead: 'Pick a PlayLink app and choose its original APK file. This page turns it into a package for your console. The file stays on your computer: everything happens in this browser tab.',
    app: 'App', target: 'Device', file: 'Your APK file', go: 'Build the package', soon: 'planned', ready: 'ready', untested: 'first version, untested',
    drop: 'Choose an APK file or drop it here', extraFile: 'Your OBB file', dropExtra: 'Choose an OBB file or drop it here', expectedExtra: (name) => `Game data from the same installation: ${name}`, expected: (a) => `The original, unmodified “${a.name}” APK, version ${a.apkVersion}`,
    legal: 'Unofficial project, not affiliated with Sony Interactive Entertainment. This page contains no artwork, sound or text from the games. Use a file you have the right to use, and do not share the finished package.',
    version: 'Version', loading: 'Downloading the tool…', loadingNote: 'The first time this is a dozen or so MB.',
    checking: 'Checking the signature and version of the APK…', working: 'Preparing pictures, sounds and texts…', of: (a, b) => `File ${a} of ${b}`,
    done: 'The package is ready', failed: 'The package could not be built', save: (type, mb) => `Download ${type} (${mb} MB)`,
    install: { switch: ['Unpack the ZIP to the root of the SD card. The files go to <code>/switch/</code>.', 'Start “$NAME” from the Homebrew Menu.', 'Connect the console and the PS4 to the same network and start the game on the PS4.'],
      vita: ['Copy the VPK file to a console with HENkaku or h-encore and install it in VitaShell.', 'Start “$NAME” from the home screen.', 'Connect the console and the PS4 to the same network and start the game on the PS4.'],
      ios: ['Install the IPA file with a sideloading tool such as Sideloadly, AltStore or SideStore. It signs the file with your Apple ID. iOS or iPadOS 14 or newer is required.', 'With a free Apple ID the app must be refreshed every 7 days. On iOS 16 and newer also turn on Developer Mode: Settings → Privacy & Security.', 'At the first start allow access to the local network; without it the app cannot reach the PS4.', 'Connect the device and the PS4 to the same network and start the game on the PS4.'],
      deck: ['In Desktop Mode unpack the ZIP, for example to your home folder.', 'Right-click the program in the new folder and choose “Add to Steam”. If it does not start, mark it as executable in its properties.', 'Return to Gaming Mode and start it from the library, under “Non-Steam”.', 'Connect the Steam Deck and the PS4 to the same network and start the game on the PS4.'] },
  },
};
const DEVICES = { switch: 'Nintendo Switch', vita: 'PS Vita', ios: 'iOS', deck: 'Steam Deck' };

const $ = (id) => document.getElementById(id);
let language = navigator.language.startsWith('pl') ? 'pl' : 'en';
let site, file, extra, worker, link;
let state = null;       // what the status area shows: {kind, ...}

const size = (f) => `${f.name} (${Math.round(f.size / 1e6)} MB)`;
const app = () => site.apps.find((a) => a.id === new FormData($('form')).get('app')) ?? site.apps[0];
const target = () => new FormData($('form')).get('target');

function choice(name, value, title, note, { checked = false, disabled = false } = {}) {
  const label = document.createElement('label'), input = document.createElement('input'), small = document.createElement('small');
  Object.assign(input, { type: 'radio', name, value, checked, disabled });
  small.textContent = note;
  label.append(input, title, small);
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
  if (site) {
    const chosen = app(), device = target();
    $('version').textContent = chosen.version;
    $('apps').replaceChildren(...site.apps.map((a) => choice('app', a.id, a.name, a.localName, { checked: a === chosen })));
    const usable = Object.keys(chosen.targets).filter((k) => chosen.targets[k]);
    const current = usable.includes(device) ? device : usable[0];
    $('targets').replaceChildren(...Object.keys(chosen.targets).map((k) =>
      choice('target', k, DEVICES[k], usable.includes(k) ? t[chosen.targets[k].status] : t.soon, { checked: k === current, disabled: !usable.includes(k) })));
    $('expected').textContent = t.expected(chosen);
    $('extra-field').hidden = !chosen.extra;           // some games keep their data in a second file
    if (chosen.extra) $('expected-extra').textContent = t.expectedExtra(chosen.extra.name);
  }
  $('go').disabled = !site || !file || Boolean(app().extra && !extra) || Boolean(worker);
  $('status').hidden = !state;
  if (!state) return;
  const { kind } = state;
  $('status').className = kind === 'failed' ? 'bad' : '';
  $('message').textContent = t[kind];
  $('progress').hidden = kind === 'done' || kind === 'failed';
  if (kind === 'working') $('progress').value = Math.min(1, state.count / state.steps); else $('progress').removeAttribute('value');
  $('detail').textContent = kind === 'working' ? t.of(state.count, state.steps) : kind === 'loading' ? t.loadingNote : state.error ?? '';
  $('download').hidden = $('install').hidden = kind !== 'done';
  if (kind === 'done') {
    $('download').href = link;
    $('download').download = state.name;
    $('download').textContent = t.save(state.output.toUpperCase(), Math.ceil(state.size / 1e6));
    $('install').innerHTML = t.install[state.target].map((s) => `<li>${s.replace('$NAME', state.app)}</li>`).join('');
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
$('form').addEventListener('change', (e) => { if (e.target.type === 'radio') draw(); });
for (const type of ['dragover', 'dragleave', 'drop']) {
  document.addEventListener(type, (e) => {
    e.preventDefault();         // a file dropped beside the field must not replace the page
    for (const id of ['drop', 'drop-extra']) $(id).classList.toggle('over', type === 'dragover');
    if (type === 'drop') for (const f of e.dataTransfer.files) choose(f);
  });
}
$('form').addEventListener('submit', (e) => {
  e.preventDefault();
  if (worker || !file || (app().extra && !extra)) return;
  const chosen = app(), device = target(), { output } = chosen.targets[device];
  if (link) URL.revokeObjectURL(link);
  link = null;
  worker = new Worker('worker.js', { type: 'module' });
  worker.onerror = (x) => finish({ kind: 'failed', error: x.message ?? '' });
  worker.onmessage = ({ data }) => {
    if (data.kind === 'done') {
      link = URL.createObjectURL(data.zip);
      finish({ kind: 'done', size: data.zip.size, target: device, output, app: chosen.name, name: `${chosen.id}-${device}-${chosen.version}.${output}` });
    } else if (data.kind === 'failed') finish(data);
    else show({ ...data, steps: chosen.targets[device].steps ?? chosen.steps });
  };
  worker.postMessage({ app: chosen, target: device, file, extra: chosen.extra ? extra : undefined });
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
