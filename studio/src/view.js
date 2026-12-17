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

// Input parsing only (no profile rule): a typed string is a number or it is refused (null).
// Number() on the trimmed text, no prefix acceptance (12abc, empty and hex are refused).
const DECIMAL = /^[+-]?(\d+\.?\d*|\.\d+)(e[+-]?\d+)?$/i;
function typedNumber(text) {
  const t = String(text).trim().replace(",", ".");
  if (!DECIMAL.test(t)) return null;
  const v = Number(t);
  return Number.isFinite(v) ? v : null;
}

// Typed decimal degrees to whole milli-degrees (the module converts them to units).
// Refused (null): not a number, negative, or beyond 32 bits. Range rules are the module's.
export function mdegOfTyped(text) {
  const v = typedNumber(text);
  if (v === null || v < 0) return null;
  const m = Math.round(v * 1000);
  return Number.isInteger(m) && m <= 4294967295 ? m : null;
}

// Typed whole number for an operation argument. Refused (null): not an integer, negative, or beyond 32 bits.
export function wholeOfTyped(text) {
  const v = typedNumber(text);
  return v !== null && Number.isInteger(v) && v >= 0 && v <= 4294967295 ? v : null;
}

// Milli-degrees to a decimal text without trailing zeros.
export function degText(mdeg) {
  return String(Number((mdeg / 1000).toFixed(3)));
}
