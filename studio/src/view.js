// Pixel mapping for the lanes. The only place in the page's code that knows the 16-bit angle
// scale; every other value comes from the module.
export const PLOT_W = 1024;

// Plot x of an angle in module units (0 to 65536).
export function xOfUnits(u) {
  return (u * PLOT_W) / 65536;
}
