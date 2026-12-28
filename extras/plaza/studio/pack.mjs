// All versions store a big-endian count and CRC over decoded bytes after byte 11.
// Keep the source bytes intact. A canvas round trip can change alpha edges.
const tga = [0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 64, 0, 96, 0, 32, 40];
const stride = tga.length + 64 * 96 * 4;
const legacyMagic = 0x4c505231, sceneMagic = 0x4c505232, compactMagic = 0x4c505233;
export const packLimit = 16 + 8 * stride;

// Older browsers lack the direct typed-array decoder. Fill one preallocated
// buffer rather than building an intermediate array of character codes.
export function decode64(text) {
  if (typeof Uint8Array.fromBase64 === 'function') return Uint8Array.fromBase64(text);
  const binary = atob(text);
  const bytes = new Uint8Array(binary.length);
  for (let i = 0; i < binary.length; i++) bytes[i] = binary.charCodeAt(i);
  return bytes;
}

// All formats use the same CRC-32 as zlib. Reuse a 1 KiB table across all packs.
const crcTable = Uint32Array.from({ length: 256 }, (_, value) => {
  for (let bit = 0; bit < 8; bit++) value = (value >>> 1) ^ ((value & 1) ? 0xedb88320 : 0);
  return value;
});

function crc(bytes) {
  let value = -1;
  for (let i = 0; i < bytes.length; i++) value = (value >>> 8) ^ crcTable[(value ^ bytes[i]) & 255];
  return ~value >>> 0;
}

function checkImage(image) {
  if (image.length !== stride || tga.some((v, i) => v !== image[i])) throw Error('Invalid sprite');
  for (let a = 21; a < stride; a += 4) if (image[a]) return;
  throw Error('Invisible sprite');
}

function checkHeader(bytes) {
  if (bytes.length < 12 || bytes.length > packLimit) throw Error('Invalid pack size');
  const header = new DataView(bytes.buffer, bytes.byteOffset, 12);
  const magic = header.getUint32(0), count = header.getUint32(4);
  if (magic !== legacyMagic && magic !== sceneMagic && magic !== compactMagic) throw Error('Unknown pack version');
  const offset = magic === legacyMagic ? 12 : 16;
  const length = offset + count * stride;
  if (count < 1 || count > 8 || bytes.length <= offset ||
      (magic === compactMagic ? bytes.length >= length : bytes.length !== length)) throw Error('Invalid pack length');
  if (offset === 16 && (bytes[12] > 3 || bytes[13] > 1 || bytes[14] || bytes[15])) {
    throw Error('Invalid scene settings');
  }
  return { magic, count, offset, length, checksum: header.getUint32(8) };
}

function parseRecords(bytes, { count, offset, checksum }) {
  if (checksum !== crc(bytes.subarray(12))) throw Error('Invalid pack checksum');
  const images = Array.from({ length: count }, (_, i) => {
    const image = bytes.subarray(offset + i * stride, offset + (i + 1) * stride);
    checkImage(image);
    return image;
  });
  return {
    images,
    world: offset === 16 ? bytes[12] : 0,
    still: offset === 16 && bytes[13] === 1,
  };
}

// The embedded catalog contains raw LPR1 records inside a separate transport stream.
export function readPack(bytes) {
  const header = checkHeader(bytes);
  if (header.magic === compactMagic) throw Error('Use openPack for compressed data');
  return parseRecords(bytes, header);
}

export function unpack(bytes) {
  return readPack(bytes).images;
}

function checkScene(world, still) {
  if (!Number.isInteger(world) || world < 0 || world > 3 || typeof still !== 'boolean') {
    throw Error('Invalid scene settings');
  }
}

function encodeRecords(images, world, still, scene) {
  if (images.length < 1 || images.length > 8) throw Error('Select one to eight residents');
  checkScene(world, still);
  const offset = scene ? 16 : 12;
  const bytes = new Uint8Array(offset + stride * images.length);
  const header = new DataView(bytes.buffer);
  header.setUint32(0, scene ? sceneMagic : legacyMagic);
  header.setUint32(4, images.length);
  if (scene) {
    bytes[12] = world;
    bytes[13] = Number(still);
  }
  images.forEach((image, i) => {
    checkImage(image);
    bytes.set(image, offset + stride * i);
  });
  header.setUint32(8, crc(bytes.subarray(12)));
  return bytes;
}

export function pack(images, world = 0, still = false) {
  return encodeRecords(images, world, still, world !== 0 || still);
}

// Read straight into the caller's bounded output, including for untrusted files.
async function inflateInto(bytes, output) {
  const length = output.length;
  if (bytes.length > length) throw Error('Oversized set');
  let offset = 0;
  // Feed small slices so a hostile stream cannot expand the entire file
  // into an internal queue before the output bound is checked.
  let cursor = 0;
  const source = new ReadableStream({
    pull(controller) {
      const end = Math.min(cursor + 2048, bytes.length);
      controller.enqueue(bytes.subarray(cursor, end));
      cursor = end;
      if (cursor === bytes.length) controller.close();
    },
  });
  const reader = source.pipeThrough(new DecompressionStream('deflate')).getReader();
  for (;;) {
    const {done, value} = await reader.read();
    if (done) break;
    if (value.length > length - offset) {
      await reader.cancel();
      throw Error('Oversized set');
    }
    output.set(value, offset);
    offset += value.length;
  }
  if (offset !== length) throw Error('Incomplete set');
  return output;
}

export async function expand(bytes) {
  return inflateInto(bytes, new Uint8Array(12 + 8 * stride));
}

export async function openPack(bytes) {
  const header = checkHeader(bytes);
  if (header.magic !== compactMagic) return parseRecords(bytes, header);
  const decoded = new Uint8Array(header.length);
  decoded.set(bytes.subarray(0, header.offset));
  await inflateInto(bytes.subarray(header.offset), decoded.subarray(header.offset));
  return parseRecords(decoded, header);
}

// Compress just the sprite records. A new backdrop or motion choice changes
// the prefix and checksum, so switching scenes never reruns the compressor.
// The returned writer is synchronous to keep downloads in the click gesture.
export async function prepareCast(images) {
  const raw = encodeRecords(images, 0, false, true);
  const compatible = (world = 0, still = false) => pack(images, world, still);
  if (typeof CompressionStream !== 'function') return compatible;
  const stream = new Blob([raw.subarray(16)]).stream().pipeThrough(new CompressionStream('deflate'));
  const compressed = new Uint8Array(await new Response(stream).arrayBuffer());
  if (compressed.length + 16 >= raw.length - 4) return compatible;

  return (world = 0, still = false) => {
    checkScene(world, still);
    raw[12] = world;
    raw[13] = Number(still);
    const output = new Uint8Array(16 + compressed.length);
    output.set(raw.subarray(0, 16));
    const header = new DataView(output.buffer);
    header.setUint32(0, compactMagic);
    header.setUint32(8, crc(raw.subarray(12)));
    output.set(compressed, 16);
    return output;
  };
}

export async function compactPack(images, world = 0, still = false) {
  return (await prepareCast(images))(world, still);
}
