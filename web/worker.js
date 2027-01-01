// Runs the Python tool of an app on the user's APK. Nothing is uploaded.
const PYODIDE = 'https://cdn.jsdelivr.net/pyodide/v314.0.8/full/';

async function load(url) {
  const answer = await fetch(url);
  if (!answer.ok) throw new Error(`${url}: ${answer.status}`);
  const data = new Uint8Array(await answer.arrayBuffer());
  if (!data.length) throw new Error('Program do pobierania przejął plik tej strony. Wyłącz go na chwilę i spróbuj ponownie. / A download manager took a file of this page. Turn it off for a moment and try again.');
  return data;
}

// The APK and the OBB inside an XAPK, which is a ZIP with both. They are only cut out, so even big ones need no memory.
async function parts(file) {
  const end = Math.max(0, file.size - 65557), tail = new DataView(await file.slice(end).arrayBuffer());
  let at = tail.byteLength - 22;
  while (at >= 0 && tail.getUint32(at, true) !== 0x06054b50) at--;
  if (at < 0) return {};
  const from = tail.getUint32(at + 16, true), list = new DataView(await file.slice(from, from + tail.getUint32(at + 12, true)).arrayBuffer());
  const found = {};
  for (let i = 0; i + 46 <= list.byteLength && list.getUint32(i, true) === 0x02014b50;) {
    const length = list.getUint16(i + 28, true), name = new TextDecoder().decode(new Uint8Array(list.buffer, i + 46, length));
    const member = { method: list.getUint16(i + 10, true), packed: list.getUint32(i + 20, true), size: list.getUint32(i + 24, true), start: list.getUint32(i + 42, true) };
    if (name === 'AndroidManifest.xml') return { apk: file };         // an APK with another name
    if (/^[^/]+\.apk$/.test(name) && !(found.apk?.size > member.size)) found.apk = member;
    if (/^Android\/obb\/.*\/main\.[^/]*\.obb$/.test(name)) found.obb = member;
    i += 46 + length + list.getUint16(i + 30, true) + list.getUint16(i + 32, true);
  }
  for (const [kind, { method, packed, start }] of Object.entries(found)) {
    const head = new DataView(await file.slice(start, start + 30).arrayBuffer());
    const from = start + 30 + head.getUint16(26, true) + head.getUint16(28, true), data = file.slice(from, from + packed);
    found[kind] = method ? await new Response(data.stream().pipeThrough(new DecompressionStream('deflate-raw'))).blob() : data;
  }
  return found;
}

self.onmessage = async ({ data: { app, target, file, extra, stamp } }) => {
  try {
    if (/\.xapk$/i.test(file.name)) {
      const inside = await parts(file);
      if (!inside.apk) throw new Error('W pliku XAPK nie ma APK. / There is no APK in the XAPK file.');
      file = inside.apk;
      if (app.extra) extra = inside.obb ?? extra;
      if (app.extra && !extra) throw new Error('W pliku XAPK nie ma OBB. / There is no OBB in the XAPK file.');
    }
    const base = `apps/${app.id}/`;
    const [{ loadPyodide }, program, ...sources] = await Promise.all([
      import(`${PYODIDE}pyodide.mjs`),
      load(`${base}${app.targets[target].runtime}?v=${stamp}`),
      ...app.files.map((name) => load(`${base}tool/${name}?v=${stamp}`)),
    ]);
    const python = await loadPyodide({ indexURL: PYODIDE });
    await python.loadPackage(['numpy', 'pillow']);
    python.FS.mkdir('/tool');
    app.files.forEach((name, i) => python.FS.writeFile(`/tool/${name}`, sources[i]));
    python.FS.mkdir('/apk');        // read from the disk as needed, not copied into memory
    python.FS.mount(python.FS.filesystems.WORKERFS, { blobs: [{ name: 'app.apk', data: file }, ...(extra ? [{ name: 'extra.obb', data: extra }] : [])] }, '/apk');

    self.postMessage({ kind: 'checking' });
    const globals = python.toPy({ module: app.module, target, more: extra ? { extra_path: '/apk/extra.obb' } : {} });
    globals.set('program', python.toPy(program));
    globals.set('progress', (count) => self.postMessage({ kind: 'working', count }));
    const error = python.runPython(`
import importlib, sys, zipfile
sys.path.insert(0, "/tool")
error = None
try:
    tool = importlib.import_module(module)
    with open("/result", "wb") as f:
        f.write(tool.build("/apk/app.apk", target, bytes(program), progress, **more))
except zipfile.BadZipFile:
    error = "To nie jest plik APK. / This is not an APK file."
except Exception as e:
    error = str(e) or type(e).__name__
error`, { globals });
    if (error) self.postMessage({ kind: 'failed', error });
    else self.postMessage({ kind: 'done', zip: new Blob([python.FS.readFile('/result')], { type: 'application/octet-stream' }) });
  } catch (error) {
    self.postMessage({ kind: 'failed', error: String(error?.message ?? error) });
  }
};
