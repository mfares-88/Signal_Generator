// Pixel and unit mapping for the lanes. The only place in the page's code that knows the 16-bit
// angle scale; every other value comes from the module.
export const PLOT_W = 1024;

// Plot x of an angle in module units (0 to 65536).
export function xOfUnits(u) {
  return (u * PLOT_W) / 65536;
}

// Module units of a pointer position: round((clientX - left) * 65536 / width), clamped to 0..65536.
export function rawOfClient(clientX, left, width) {
  const r = Math.round(((clientX - left) * 65536) / width);
  return Math.min(65536, Math.max(0, r));
}

// Hit tolerance of 6 CSS px in module units.
export function toleranceOf(width) {
  return Math.round((6 * 65536) / width);
}

// Typed decimal degrees to whole milli-degrees (the module converts them to units). Not a number: 0.
export function mdegOfTyped(text) {
  const v = Number.parseFloat(String(text).trim().replace(",", "."));
  if (!Number.isFinite(v) || v < 0) return 0;
  return Math.min(4294967295, Math.round(v * 1000));
}

// Milli-degrees to a decimal text without trailing zeros.
export function degText(mdeg) {
  return String(Number((mdeg / 1000).toFixed(3)));
}
