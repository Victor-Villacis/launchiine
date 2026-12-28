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
