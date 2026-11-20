// Exercise the real ESNAP container and Ondra component codecs, not a copy.
const fs = require('fs');
const vm = require('vm');
const assert = require('assert');
const [reference, input, output] = process.argv.slice(2);
const plain = value => JSON.parse(JSON.stringify(value));
const context = vm.createContext({console, ArrayBuffer, DataView, Uint8Array,
  Uint16Array, Float32Array, Float64Array, TextEncoder, TextDecoder, Date, window: {}});
for (const name of ['ESnap.js', 'Z80.js', 'SN76489.js']) {
  vm.runInContext(fs.readFileSync(reference + '/' + name, 'utf8'), context);
}
context.window.ESnap = context.ESnap;
const source = fs.readFileSync(reference + '/ondra.js', 'utf8');
const begin = source.indexOf('const ESNAP_MACHINE_ID =');
const end = source.indexOf('function restoreSnapshotBuffer(', begin);
assert(begin >= 0 && end > begin);
context.MEM_SIZE = 65536;
vm.runInContext(source.slice(begin, end), context);
const file = fs.readFileSync(input);
const data = file.buffer.slice(file.byteOffset, file.byteOffset + file.byteLength);
const parsed = context.parseSnapshotBuffer(data);
assert.strictEqual(parsed.meta.machineId, 'ondra-spo186');
context.cpu = new context.Z80({mem_read: () => 0, mem_write: () => {},
                               io_read: () => 255, io_write: () => {}});
context.cpu.setState(parsed.cpu);
assert.deepStrictEqual(plain(context.cpu.getState()), plain(parsed.cpu));
context.psg = parsed.psg ? new context.window.SN76489() : null;
if (context.psg) context.psg.setState(parsed.psg);
context.mem = parsed.ram;
context.rom = parsed.rom;
Object.assign(context, parsed.machine, parsed.time);
context.paused = parsed.paused;
const exported = context.createSnapshotBuffer();
const again = context.parseSnapshotBuffer(exported);
for (const key of ['cpu', 'machine', 'time', 'psg']) {
  assert.deepStrictEqual(plain(again[key]), plain(parsed[key]));
}
assert.deepStrictEqual(Array.from(again.ram), Array.from(parsed.ram));
assert.deepStrictEqual(Array.from(again.rom), Array.from(parsed.rom));
// Exact binary component equality proves packed flags, integer widths and
// all four Q32 phases survived JS number conversion without rounding.
const originalChunks = context.ESnap.decode(data).chunks;
const newChunks = context.ESnap.decode(exported).chunks;
const cpuChunk = newChunks.find(c => c.type === 'CPU ' && c.instance === 0);
assert(cpuChunk && cpuChunk.data.length === 40);
assert.strictEqual(Buffer.from(cpuChunk.data.subarray(0, 4)).toString('ascii'), 'Z80 ');
const envelope = new DataView(cpuChunk.data.buffer, cpuChunk.data.byteOffset, 8);
assert.strictEqual(envelope.getUint16(4, true), 1);
assert.strictEqual(envelope.getUint16(6, true), 0);
assert(!newChunks.some(c => c.type === 'CPUZ'));
for (const chunk of originalChunks) {
  if (chunk.type === 'META') continue;
  const other = newChunks.find(c => c.type === chunk.type && c.instance === chunk.instance);
  assert(other);
  assert.deepStrictEqual(Array.from(other.data), Array.from(chunk.data));
}
fs.writeFileSync(output, Buffer.from(exported));
// Create an independently changed web snapshot too, including paused UI state.
const state = context.cpu.getState();
Object.assign(state, {a: 0x42, ix: 0xBEEF, iy: 0x1234, iff1: 1, iff2: 1,
  imode: 1, halted: true, do_delayed_ei: false, do_delayed_di: false, cycle_counter: 0});
context.cpu.setState(state);
context.masterTstates += 0x100000003;
context.totalFrames += 0x100000001;
context.paused = true;
context.mem[0xA123] ^= 0x5A;
fs.writeFileSync(output + '.changed.esnap', Buffer.from(context.createSnapshotBuffer()));
console.log('PASS: real webulator ESNAP import/export, byte-exact CPU/RAM/ROM/PSG Q32/time, and independently changed web snapshot');
