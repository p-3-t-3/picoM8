// Reference trace from the Mato webulator for tools/host (test-pmd85).
//   node mato_trace.mjs <webulator dir> <rom> <frames> [eol_from eol_to]
// Prints one line per frame: frame, PC, total T-states, VRAM hash
// (the visible 48 bytes of each of the 256 rows, h = h * 31 + byte).
import { pathToFileURL } from 'node:url';
import fs from 'node:fs';
import path from 'node:path';

const [dir, romPath, framesArg, eolFrom = '-1', eolTo = '-1'] = process.argv.slice(2);
const { MatoMachine } = await import(pathToFileURL(path.join(dir, 'src', 'mato.js')).href);
const m = new MatoMachine(new Uint8Array(fs.readFileSync(romPath)));
const out = [];
for (let f = 0; f < +framesArg; f++) {
  m.eol = f >= +eolFrom && f < +eolTo;
  m.runFrame();
  let h = 0;
  for (let y = 0; y < 256; y++)
    for (let x = 0; x < 48; x++) h = (Math.imul(h, 31) + m.ram[0xC000 + y * 64 + x]) >>> 0;
  out.push(`${f} ${m.cpu.pc} ${m.cpu.cycles} ${h}`);
}
console.log(out.join('\n'));
