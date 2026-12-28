// LPR1 uses big-endian counts and a CRC over 64 × 96 BGRA images.
// Keep the source bytes intact. A canvas round trip can change alpha edges.
const tga = [0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 64, 0, 96, 0, 32, 40];
const stride = tga.length + 64 * 96 * 4;
const magic = 0x4c505231;

function crc(bytes) {
  let value = -1;
  for (const byte of bytes) {
    value ^= byte;
    for (let i = 0; i < 8; i++) value = (value >>> 1) ^ ((value & 1) ? 0xedb88320 : 0);
  }
  return ~value >>> 0;
}

function checkImage(image) {
  if (image.length !== stride || tga.some((v, i) => v !== image[i])) throw Error('Invalid sprite');
  for (let a = 21; a < stride; a += 4) if (image[a]) return;
  throw Error('Invisible sprite');
}

export function unpack(bytes) {
  if (bytes.length < 12) throw Error('Incomplete pack');
  const header = new DataView(bytes.buffer, bytes.byteOffset, 12);
  const count = header.getUint32(4);
  if (header.getUint32(0) !== magic || count < 1 || count > 8 || bytes.length !== 12 + stride * count ||
      header.getUint32(8) !== crc(bytes.subarray(12))) throw Error('Invalid pack');
  return Array.from({ length: count }, (_, i) => {
    const image = bytes.subarray(12 + i * stride, 12 + (i + 1) * stride);
    checkImage(image);
    return image;
  });
}

export function pack(images) {
  if (images.length < 1 || images.length > 8) throw Error('Select one to eight residents');
  const bytes = new Uint8Array(12 + stride * images.length);
  const header = new DataView(bytes.buffer);
  header.setUint32(0, magic);
  header.setUint32(4, images.length);
  images.forEach((image, i) => {
    checkImage(image);
    bytes.set(image, 12 + stride * i);
  });
  header.setUint32(8, crc(bytes.subarray(12)));
  return bytes;
}
