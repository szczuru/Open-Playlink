// Runs the Python tool of an app on the user's APK. Nothing is uploaded.
const PYODIDE = 'https://cdn.jsdelivr.net/pyodide/v314.0.8/full/';

async function load(url) {
  const answer = await fetch(url);
  if (!answer.ok) throw new Error(`${url}: ${answer.status}`);
  return new Uint8Array(await answer.arrayBuffer());
}

self.onmessage = async ({ data: { app, target, file, extra, stamp } }) => {
  try {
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
