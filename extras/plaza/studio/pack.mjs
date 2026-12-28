// LPR1 and LPR2 store big-endian counts and a CRC over everything after byte 11.
// Keep the source bytes intact. A canvas round trip can change alpha edges.
const tga = [0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 64, 0, 96, 0, 32, 40];
const stride = tga.length + 64 * 96 * 4;
const legacyMagic = 0x4c505231, sceneMagic = 0x4c505232;

// Older browsers lack the direct typed-array decoder. Fill one preallocated
// buffer rather than building an intermediate array of character codes.
export function decode64(text) {
  if (typeof Uint8Array.fromBase64 === 'function') return Uint8Array.fromBase64(text);
  const binary = atob(text);
  const bytes = new Uint8Array(binary.length);
  for (let i = 0; i < binary.length; i++) bytes[i] = binary.charCodeAt(i);
  return bytes;
}

// Both formats use the same CRC-32 as zlib. Reuse a 1 KiB table across all packs.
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

export function readPack(bytes) {
  if (bytes.length < 12) throw Error('Incomplete pack');
  const header = new DataView(bytes.buffer, bytes.byteOffset, 12);
  const magic = header.getUint32(0), count = header.getUint32(4);
  if (magic !== legacyMagic && magic !== sceneMagic) throw Error('Unknown pack version');
  const offset = magic === sceneMagic ? 16 : 12;
  if (count < 1 || count > 8 || bytes.length !== offset + stride * count ||
      header.getUint32(8) !== crc(bytes.subarray(12))) throw Error('Invalid pack');
  if (magic === sceneMagic && (bytes[12] > 3 || bytes[13] > 1 || bytes[14] || bytes[15])) {
    throw Error('Invalid scene settings');
  }
  const images = Array.from({ length: count }, (_, i) => {
    const image = bytes.subarray(offset + i * stride, offset + (i + 1) * stride);
    checkImage(image);
    return image;
  });
  return {
    images,
    world: magic === sceneMagic ? bytes[12] : 0,
    still: magic === sceneMagic && bytes[13] === 1,
  };
}

export function unpack(bytes) {
  return readPack(bytes).images;
}

export function pack(images, world = 0, still = false) {
  if (images.length < 1 || images.length > 8) throw Error('Select one to eight residents');
  if (!Number.isInteger(world) || world < 0 || world > 3 || typeof still !== 'boolean') {
    throw Error('Invalid scene settings');
  }
  // Keep a moving Classic lineup byte-compatible with previous Launchiine versions.
  const scene = world !== 0 || still;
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
