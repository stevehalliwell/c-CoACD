// Run one native benchmark process per mesh, serially, with a per-case timeout.
// Usage: node scripts/run-bench-corpus.mjs --help
import { spawn } from 'node:child_process';
import { createReadStream } from 'node:fs';
import { mkdir, open, readFile, writeFile } from 'node:fs/promises';
import { createHash } from 'node:crypto';
import { dirname, resolve } from 'node:path';

const usage = `Usage: node scripts/run-bench-corpus.mjs EXE MANIFEST OUTPUT [--repeat N] [--timeout SECONDS] [--reference DIR] [--cold-only]
Manifest: {"cases":[{"id":"mesh-id","obj":"mesh.obj","sha256":"64 hex digits",
                    "coldOnly":false,"probes":[["opening","clear",0,0,0,1,0,0]]}]}
OBJ paths are relative to the manifest. coldOnly and probes are optional. Output directory must not exist.
Write one TSV and log per case, plus result.json. Return nonzero if any case fails or times out.
Keep manifests and reports for private fixtures in an ignored local directory.`;
const idPattern = /^[A-Za-z0-9][A-Za-z0-9_-]{0,79}$/;
function requireThat(ok, message) { if (!ok) throw new Error(message); }

async function digest(path) {
    const hash = createHash('sha256');
    for await (const chunk of createReadStream(path)) hash.update(chunk);
    return hash.digest('hex');
}

function run(exe, args, out, err, timeout) {
    return new Promise(resolve => {
        const child = spawn(exe, args, { stdio: ['ignore', out, err], windowsHide: true });
        let timedOut = false, spawnError;
        const timer = setTimeout(() => { timedOut = true; child.kill('SIGKILL'); }, timeout * 1000);
        child.on('error', error => { spawnError = error.code ?? 'spawn_error'; });
        child.on('close', (exit, signal) => {
            clearTimeout(timer);
            resolve({ exit, signal, status: timedOut ? 'timeout' : spawnError ?? (exit === 0 ? 'complete' : 'failed') });
        });
    });
}

async function main(argv) {
    if (argv.length === 1 && argv[0] === '--help') { console.log(usage); return; }
    requireThat(argv.length >= 3, usage);
    const [exe, recipe, output] = argv.slice(0, 3).map(path => resolve(path));
    let repeat = 3, timeout = 120, reference, coldOnly = false;
    for (let i = 3; i < argv.length; ++i) {
        const flag = argv[i];
        if (flag === '--cold-only') { coldOnly = true; continue; }
        const value = argv[++i];
        requireThat(value && !value.startsWith('--'), 'missing option value; see --help');
        if (flag === '--repeat') repeat = Number(value);
        else if (flag === '--timeout') timeout = Number(value);
        else if (flag === '--reference') reference = resolve(value);
        else throw new Error('unknown option; see --help');
    }
    requireThat(Number.isInteger(repeat) && repeat >= 1 && repeat <= 10, '--repeat must be 1..10');
    requireThat(Number.isInteger(timeout) && timeout >= 1 && timeout <= 3600, '--timeout must be 1..3600 seconds');
    const { cases } = JSON.parse(await readFile(recipe, 'utf8'));
    requireThat(Array.isArray(cases) && cases.length > 0 && cases.length <= 64, 'invalid cases list');
    const ids = new Set();
    const verified = [];
    for (const { id, obj, sha256, probes = [], coldOnly: caseColdOnly = false } of cases) {
        requireThat(typeof id === 'string' && idPattern.test(id) && !ids.has(id.toLowerCase()), 'invalid or duplicate case ID');
        ids.add(id.toLowerCase());
        requireThat(typeof obj === 'string' && obj.length > 0 && /^[a-f0-9]{64}$/.test(sha256), `invalid OBJ record for ${id}`);
        const mesh = resolve(dirname(recipe), obj);
        requireThat(await digest(mesh) === sha256, `OBJ SHA-256 mismatch for ${id}`);
        requireThat(Array.isArray(probes) && probes.every(p => Array.isArray(p) && p.length === 8 &&
            typeof p[0] === 'string' && idPattern.test(p[0]) && ['clear', 'blocked'].includes(p[1]) &&
            p.slice(2).every(Number.isFinite)), `invalid probes for ${id}`);
        requireThat(typeof caseColdOnly === 'boolean', `invalid coldOnly setting for ${id}`);
        verified.push({ id, mesh, probes, caseColdOnly });
    }
    await mkdir(output);
    const results = [];
    for (const { id, mesh, probes, caseColdOnly } of verified) {
        const args = ['--no-controls', '--repeat', String(repeat), '--mesh', id, mesh];
        const cold = coldOnly || caseColdOnly;
        if (cold) args.push('--cold-only');
        if (reference) args.push('--reference', resolve(reference, `${id}.tsv`));
        for (const p of probes) args.push('--probe', id, ...p.map(String));
        const out = await open(resolve(output, `${id}.tsv`), 'wx');
        const err = await open(resolve(output, `${id}.log`), 'wx');
        let status;
        try { status = await run(exe, args, out.fd, err.fd, timeout); }
        finally { await Promise.all([out.close(), err.close()]); }
        const report = await readFile(resolve(output, `${id}.tsv`), 'utf8');
        const row = report.split(/\r?\n/).find(line => line.startsWith(`case\t${id}\t`));
        const grade = row?.split('\t').at(-1) ?? null;
        if (status.status === 'complete' && !['baseline', 'exact', 'equivalent'].includes(grade)) status.status = 'invalid_report';
        results.push({ id, grade, scope: cold ? 'cold-only' : 'full', ...status });
    }
    const result = JSON.stringify({ repeat, timeout, coldOnly, cases: results });
    await writeFile(resolve(output, 'result.json'), `${result}\n`, { encoding: 'utf8', flag: 'wx' });
    console.log(result);
    if (results.some(row => row.status !== 'complete')) process.exitCode = 1;
}

main(process.argv.slice(2)).catch(error => {
    console.error(`Bench corpus: ${error.code ? `IO failure (${error.code})` : error.message}`);
    process.exitCode = 1;
});
