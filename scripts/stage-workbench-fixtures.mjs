// Stage the local Workbench GLB corpus under ignored build/bench-private/.
// No downloads. Sources are read-only; outputs use anonymous IDs and never overwrite.
import { createHash } from 'node:crypto';
import { mkdir, readFile, stat, writeFile } from 'node:fs/promises';
import { isAbsolute, join, relative, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';

const output = fileURLToPath(new URL('../build/bench-private/', import.meta.url));
const limit = 350000;
const sha = bytes => createHash('sha256').update(bytes).digest('hex');
const text = new TextDecoder('utf-8', { fatal: true });
function requireThat(ok, message) { if (!ok) throw new Error(message); }

function readGlb(source) {
    requireThat(source.length >= 28 && source.toString('ascii', 0, 4) === 'glTF' &&
        source.readUInt32LE(4) === 2 && source.readUInt32LE(8) === source.length &&
        source.toString('ascii', 16, 20) === 'JSON', 'invalid GLB header');
    const end = 20 + source.readUInt32LE(12);
    requireThat(end <= source.length - 8 && source.toString('ascii', end + 4, end + 8) === 'BIN\0' &&
        end + 8 + source.readUInt32LE(end) === source.length, 'invalid GLB buffer chunk');
    const json = JSON.parse(text.decode(source.subarray(20, end)));
    const bytes = source.subarray(end + 8);
    requireThat(json.buffers?.length === 1 && !json.buffers[0].uri &&
        json.buffers[0].byteLength <= bytes.length && !json.extensionsUsed?.length &&
        !json.animations?.length && !json.skins?.length, 'unsupported GLB features');
    return { json, bytes };
}

function accessor(glb, id, type, widths) {
    const { json, bytes } = glb;
    const a = json.accessors?.[id], v = json.bufferViews?.[a?.bufferView];
    const width = widths[a?.componentType];
    requireThat(a?.type === type && width && !a.sparse && !a.normalized && v?.buffer === 0 &&
        Number.isInteger(a.count) && a.count > 0 && a.count <= 3 * limit &&
        Number.isInteger(v.byteLength) && v.byteLength > 0, 'unsupported geometry accessor');
    const vStart = v.byteOffset ?? 0, start = a.byteOffset ?? 0, stride = v.byteStride ?? width;
    requireThat([vStart, start, stride].every(n => Number.isInteger(n) && n >= 0) && stride >= width &&
        vStart + v.byteLength <= Math.min(bytes.length, json.buffers[0].byteLength) &&
        start + (a.count - 1) * stride + width <= v.byteLength, 'geometry accessor outside buffer');
    return { count: a.count, width, offset: i => vStart + start + stride * i };
}

function transform(node) {
    requireThat(node && !node.children?.length && !node.matrix && !node.scale && node.skin === undefined &&
        !node.weights, 'expected a static root mesh with rotation and translation only');
    const translation = node.translation ?? [0, 0, 0];
    requireThat(translation.length === 3 && translation.every(Number.isFinite), 'invalid translation');
    if (!node.rotation) return (x, y, z) => [x + translation[0], y + translation[1], z + translation[2]];
    const l = Math.hypot(...node.rotation);
    requireThat(node.rotation.length === 4 && Number.isFinite(l) && l > 0, 'invalid rotation');
    const [rx, ry, rz, rw] = node.rotation.map(n => n / l);
    return (x, y, z) => {
        const a = 2 * (ry * z - rz * y), b = 2 * (rz * x - rx * z), c = 2 * (rx * y - ry * x);
        return [x + rw * a + ry * c - rz * b + translation[0],
            y + rw * b + rz * a - rx * c + translation[1],
            z + rw * c + rx * b - ry * a + translation[2]];
    };
}

function geometryObj(glb, roots) {
    const { json, bytes } = glb;
    const v = [], f = [], weld = new Map();
    for (const root of roots) {
        const node = json.nodes[root], move = transform(node);
        for (const p of json.meshes[node.mesh].primitives) {
            requireThat((p.mode ?? 4) === 4 && !p.targets, 'expected indexed static triangles');
            const points = accessor(glb, p.attributes.POSITION, 'VEC3', { 5126: 12 });
            const indices = accessor(glb, p.indices, 'SCALAR', { 5121: 1, 5123: 2, 5125: 4 });
            requireThat(indices.count % 3 === 0 && f.length + indices.count / 3 <= limit, 'triangle limit');
            const readIndex = at => indices.width === 1 ? bytes[at] :
                indices.width === 2 ? bytes.readUInt16LE(at) : bytes.readUInt32LE(at);
            const remap = new Uint32Array(points.count);
            for (let i = 0; i < indices.count; i += 3) {
                const face = [];
                for (let j = 0; j < 3; ++j) {
                    const at = readIndex(indices.offset(i + j));
                    requireThat(at < points.count, 'vertex index outside positions accessor');
                    if (remap[at] === 0) {
                        const offset = points.offset(at);
                        const point = move(bytes.readFloatLE(offset), bytes.readFloatLE(offset + 4), bytes.readFloatLE(offset + 8));
                        requireThat(point.every(Number.isFinite), 'invalid position');
                        const key = point.join(' ');
                        if (!weld.has(key)) {
                            requireThat(v.length < limit, 'vertex limit');
                            v.push(`v ${key}`);
                            weld.set(key, v.length);
                        }
                        remap[at] = weld.get(key);
                    }
                    face.push(remap[at]);
                }
                requireThat(new Set(face).size === 3, 'exact weld produced a degenerate triangle');
                f.push(`f ${face.join(' ')}`);
            }
        }
    }
    const obj = `${v.join('\n')}\n${f.join('\n')}\n`;
    return { obj, vertices: v.length, triangles: f.length, obj_sha256: sha(obj), nodes: roots };
}

async function writeOnce(path, data) {
    try { await writeFile(path, data, { encoding: 'utf8', flag: 'wx' }); }
    catch (error) {
        if (error.code !== 'EEXIST') throw error;
        requireThat(sha(await readFile(path)) === sha(data), 'existing private output differs; leave it untouched');
    }
}

async function main(args) {
    if (args[0] === '--help') {
        console.log('Usage: node scripts/stage-workbench-fixtures.mjs WORKBENCH_ROOT CORPUS_JSON');
        return;
    }
    requireThat(args.length === 2, 'expected a Workbench root and corpus JSON; see --help');
    const root = resolve(args[0]), recipe = resolve(args[1]);
    const corpus = JSON.parse(await readFile(recipe, 'utf8'));
    requireThat(Array.isArray(corpus.models) && corpus.models.length > 0 && corpus.models.length <= 16, 'invalid models list');
    const rows = [];
    const errors = [];
    for (const [i, model] of corpus.models.entries()) {
        const id = `private-${String(i + 1).padStart(2, '0')}`;
        try {
            const path = resolve(root, model.path), within = relative(root, path);
            requireThat(within && within !== '..' && !within.startsWith(`..${sep}`) && !isAbsolute(within), 'source outside Workbench root');
            requireThat((await stat(path)).size <= 64 * 1024 * 1024, 'source too large');
            const source = await readFile(path);
            const source_sha256 = sha(source);
            requireThat(source_sha256 === model.source_sha256, 'source SHA-256 mismatch');
            const glb = readGlb(source), roots = glb.json.scenes?.[glb.json.scene ?? 0]?.nodes;
            requireThat(roots?.length > 0 && roots.length <= 8, 'invalid root list');
            const whole = geometryObj(glb, roots);
            requireThat(whole.triangles === model.triangles, 'triangle count differs from corpus');
            rows.push({ id, path, source_sha256, ...whole });
            if (roots.length > 1) for (const [n, node] of roots.entries()) {
                const component = geometryObj(glb, [node]);
                rows.push({ id: `${id}-${n + 1}`, path, source_sha256, ...component });
            }
        } catch (error) {
            const reason = error.code ? `source IO failure (${error.code})` : error.message;
            errors.push({ id, reason });
        }
    }
    requireThat(rows.length > 0 && rows.length <= 16, 'no staged meshes or more than 16 results');
    await mkdir(output, { recursive: true });
    const manifest = rows.map(({ obj, ...row }) => row);
    for (const row of rows) await writeOnce(join(output, `${row.id}.obj`), row.obj);
    await writeOnce(join(output, 'manifest.local.json'), `${JSON.stringify({ recipe, meshes: manifest, errors }, null, 2)}\n`);
    console.log(JSON.stringify({ meshes: manifest.map(({ id, vertices, triangles }) => ({ id, vertices, triangles })), errors }));
    if (errors.length) process.exitCode = 1;
}

main(process.argv.slice(2)).catch(error => {
    console.error(`Private staging: ${error.code ? `IO failure (${error.code})` : error.message}`);
    process.exitCode = 1;
});
