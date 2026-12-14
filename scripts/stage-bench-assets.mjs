// Stage pinned CC0 assets as geometry-only benchmark OBJ inputs.
// Node 22+ is optional and only needed once to stage the public assets.
import { createHash } from 'node:crypto';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { Buffer } from 'node:buffer';

const polyhaven = 'https://dl.polyhaven.org/file/ph-assets/Models/gltf/';
const files = [
    [polyhaven + '1k/tea_set_01/tea_set_01_1k.gltf', '479b93c5e5f121994a5582b329132c70c2076b2990673f9169721541e5c389a2'],
    [polyhaven + '8k/tea_set_01/tea_set_01.bin', '5ddd90f031a71832842f9030c2f7f0aa07b2c96f3d3cc4aa5cfaa5dbb14aa7b0'],
];
const assets = [
    ['tea-pot', 5, '953d733d83aca84c242af4ed501452a78fd021b0310f5ea03fa998f5835f9630'],
    ['tea-lid', 9, 'ffd36721abf42adc47cca78148ad4929133e6f14916b5f05523a6cd9f6a77f41'],
];
// Keenan Crane's Spot: https://www.cs.cmu.edu/~kmcrane/Projects/ModelRepository/
const spot = [
    'https://raw.githubusercontent.com/tue-alga/meshes/012319c30ca96706a8630e10e65c0233a62d0410/dataset/a.smooth_zero/spot_crane.obj',
    'be4aa37970e0c27dba0b7043950579eed9721c5626ad52920755302f662f82d7',
];

const sha = bytes => createHash('sha256').update(bytes).digest('hex');
function required(ok, message) { if (!ok) throw new Error(message); }

async function get([url, expected]) {
    const response = await fetch(url, { signal: AbortSignal.timeout(30000) });
    required(response.ok && response.body, `download failed (${response.status}): ${url}`);
    const chunks = [];
    let size = 0;
    for await (const chunk of response.body) {
        size += chunk.byteLength;
        required(size <= 2 * 1024 * 1024, `source exceeds 2 MiB: ${url}`);
        chunks.push(chunk);
    }
    const bytes = Buffer.concat(chunks);
    required(sha(bytes) === expected, `SHA-256 mismatch: ${url}`);
    return bytes;
}

function accessor(json, bytes, id, type, componentType, width) {
    const a = json.accessors[id], view = json.bufferViews[a.bufferView];
    const stride = view.byteStride ?? width;
    const begin = (view.byteOffset ?? 0) + (a.byteOffset ?? 0);
    required(a.type === type && a.componentType === componentType && !a.sparse && !a.normalized &&
        view.buffer === 0 && stride >= width && a.count > 0 &&
        (a.byteOffset ?? 0) + (a.count - 1) * stride + width <= view.byteLength &&
        (view.byteOffset ?? 0) + view.byteLength <= bytes.length, 'unsupported or out-of-bounds accessor');
    return { count: a.count, offset: i => begin + stride * i };
}

function toObj(nodeIndex, json, bytes) {
    const { buffers, nodes, meshes, scenes } = json;
    const roots = scenes[json.scene ?? 0].nodes;
    required(buffers.length === 1 && buffers[0].uri === 'tea_set_01.bin' && buffers[0].byteLength === bytes.length &&
        !json.extensionsUsed?.length && !json.extensionsRequired?.length && !json.animations?.length &&
        !json.skins?.length, 'unexpected glTF buffer or scene features');
    const vertices = [], faces = [], weld = new Map();
    {
        const node = nodes[nodeIndex];
        required(roots.includes(nodeIndex) && !node.children && !node.matrix && !node.scale && !node.rotation,
            'expected root node with translation only');
        for (const p of meshes[node.mesh].primitives) {
            required((p.mode ?? 4) === 4 && !p.targets, 'expected indexed static triangles');
            const positions = accessor(json, bytes, p.attributes.POSITION, 'VEC3', 5126, 12);
            const indices = accessor(json, bytes, p.indices, 'SCALAR', 5123, 2);
            required(indices.count % 3 === 0, 'incomplete triangle');
            for (let i = 0; i < indices.count; i += 3) {
                const face = [];
                for (let c = 0; c < 3; ++c) {
                    const id = bytes.readUInt16LE(indices.offset(i + c));
                    required(id < positions.count, 'index outside positions accessor');
                    const offset = positions.offset(id);
                    const point = [0, 1, 2].map(axis =>
                        bytes.readFloatLE(offset + 4 * axis) + (node.translation?.[axis] ?? 0));
                    required(point.every(Number.isFinite), 'nonfinite coordinate');
                    const key = point.join(' ');
                    if (!weld.has(key)) {
                        vertices.push(`v ${key}`);
                        weld.set(key, vertices.length);
                    }
                    face.push(weld.get(key));
                }
                required(new Set(face).size === 3, 'exact weld joins vertices of a triangle');
                faces.push(`f ${face.join(' ')}`);
            }
        }
    }
    const output = `# CC0-1.0: https://polyhaven.com/license\n${vertices.join('\n')}\n${faces.join('\n')}\n`;
    return { output, vertices: vertices.length, triangles: faces.length };
}

async function main(args) {
    if (args.includes('--help')) {
        console.log('Usage: node scripts/stage-bench-assets.mjs [OUTPUT_DIR]');
        return;
    }
    required(args.length <= 1 && !args[0]?.startsWith('-'), 'expected at most one output directory');
    const dest = args[0] ?? 'build/bench-assets';
    const [jsonBytes, bytes, spotBytes] = await Promise.all([...files, spot].map(get));
    const json = JSON.parse(jsonBytes);
    const staged = assets.map(([id, node, expected]) => {
        const mesh = toObj(node, json, bytes);
        required(sha(mesh.output) === expected, `derived OBJ hash differs: ${id}`);
        return { id, ...mesh };
    });
    staged.push({ id: 'spot', output: spotBytes, vertices: 2930, triangles: 5856 });
    await mkdir(dest, { recursive: true });
    for (const row of staged) {
        const path = join(dest, `${row.id}.obj`);
        try { await writeFile(path, row.output, { encoding: 'utf8', flag: 'wx' }); }
        catch (error) {
            if (error.code !== 'EEXIST' || sha(await readFile(path)) !== sha(row.output)) throw error;
        }
        console.log(`${row.id}\t${row.vertices}\t${row.triangles}\t${sha(row.output)}`);
    }
}

main(process.argv.slice(2)).catch(error => {
    console.error(`Benchmark assets: ${error.message}`);
    process.exitCode = 1;
});
