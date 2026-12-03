/** "Direct swap" for 2 readers, "3-way swap" for 3. */
export function swapLabel(size: number): string {
  return size === 2 ? 'Direct swap' : '3-way swap';
}
