// Runs an R script in webR under Node, with a host directory at /host.
// Usage: node run.mjs <host-dir> <script.R>. Exits non-zero on an R error.
import { WebR } from 'webr';
import fs from 'node:fs';
import path from 'node:path';

const [hostDir, scriptPath] = process.argv.slice(2);
const webR = new WebR({ interactive: false });
await webR.init();
await webR.FS.mkdir('/host');
await webR.FS.mount('NODEFS', { root: path.resolve(hostDir) }, '/host');

const shelter = await new webR.Shelter();
try {
  const res = await shelter.captureR(fs.readFileSync(scriptPath, 'utf8'), {
    withAutoprint: true,
    captureStreams: true,
    captureConditions: false,
  });
  for (const o of res.output) {
    (o.type === 'stderr' ? console.error : console.log)(o.data);
  }
} catch (e) {
  console.error(`Error: ${e.message}`);
  process.exitCode = 1;
} finally {
  shelter.purge();
  webR.close();
}
