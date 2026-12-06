// Runs an R script in webR under Node, with a host directory at /host.
// Usage: node run.mjs <host-dir> <script.R>. Output is streamed as R writes
// it; exits non-zero if the script signals an R error.
import { WebR } from 'webr';
import fs from 'node:fs';
import path from 'node:path';

const [hostDir, scriptPath] = process.argv.slice(2);
const webR = new WebR({ interactive: false, RArgs: ['--quiet'] });
await webR.init();
await webR.FS.mkdir('/host');
await webR.FS.mount('NODEFS', { root: path.resolve(hostDir) }, '/host');
await webR.FS.writeFile('/tmp/script.R', fs.readFileSync(scriptPath));

const done = '<<run.mjs status ';
webR.writeConsole(
  '.status <- tryCatch({ source("/tmp/script.R", print.eval = TRUE); 0L }, ' +
    'error = function(e) { message("Error: ", conditionMessage(e)); 1L }); ' +
    `cat("\\n${done}", .status, ">>\\n", sep = "")`,
);

let status = 1;
for (;;) {
  const msg = await webR.read();
  if (msg.type === 'stdout') {
    if (msg.data.startsWith(done)) {
      status = Number.parseInt(msg.data.slice(done.length), 10);
      break;
    }
    console.log(msg.data);
  } else if (msg.type === 'stderr') {
    console.error(msg.data);
  } else if (msg.type === 'closed') {
    console.error('webR closed');
    break;
  }
}
webR.close();
process.exit(status);
