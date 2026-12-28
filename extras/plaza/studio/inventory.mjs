// Bound decompression before allocating an output controlled by embedded data.
export async function expand(bytes, length = 196764) {
  if (bytes.length > length) throw Error('Oversized set');
  const output = new Uint8Array(length);
  let offset = 0;
  const reader = new Blob([bytes]).stream().pipeThrough(new DecompressionStream('deflate')).getReader();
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

// Recognize unchanged studio sprites only. Reject a foreign or repeated image
// without failing part-way through or dropping the user's current selection.
export function identify(images, people) {
  const found = new Set();
  for (const image of images) {
    const match = people.find(({data}) => data.length === image.length && data.every((byte, i) => byte === image[i]));
    if (!match || found.has(match)) throw Error('Unknown or duplicate character');
    found.add(match);
  }
  return [...found];
}
