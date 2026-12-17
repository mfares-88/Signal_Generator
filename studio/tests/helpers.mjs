// Shared page helpers. Nothing here asks the module under test for an expected value.
import fs from "node:fs";

export async function openBytes(page, name, bytes) {
  await page.getByTestId("file-input").setInputFiles({ name, mimeType: "application/json", buffer: Buffer.from(bytes) });
}

export async function saveBytes(page) {
  const [dl] = await Promise.all([page.waitForEvent("download"), page.getByTestId("btn-save").click()]);
  return { name: dl.suggestedFilename(), bytes: fs.readFileSync(await dl.path()) };
}

async function setSelect(page, id, value) {
  const el = page.getByTestId(id);
  if ((await el.inputValue()) !== String(value)) await el.selectOption(String(value));
}
async function setText(page, id, text) {
  const el = page.getByTestId(id);
  if ((await el.inputValue()) !== text) {
    await el.fill(text);
    await el.press("Enter");
  }
}
async function setCheck(page, id, on) {
  const el = page.getByTestId(id);
  if ((await el.isChecked()) !== on) await el.setChecked(on);
}

// Drive one fixture operation row through the real controls. `row` has code, ch, index, a, b, c,
// text_hex and typed (decimal degrees typed for each degree argument).
export async function driveOp(page, row) {
  const c = row.ch;
  const typed = row.typed || [];
  switch (row.code) {
    case 0: await setCheck(page, `ch${c}-enabled`, row.a === 1); break;
    case 1: await setSelect(page, `ch${c}-mode`, row.a); break;
    case 2: await setText(page, `ch${c}-teeth`, String(row.a)); break;
    case 3:
      await setText(page, `ch${c}-duty-num`, String(row.a));
      await setText(page, `ch${c}-duty-den`, String(row.b));
      break;
    case 4: await setText(page, `ch${c}-phase`, typed[0]); break;
    case 5: await setCheck(page, `ch${c}-invert`, row.a === 1); break;
    case 7:
      await setSelect(page, `ch${c}-sensor`, row.a);
      await setSelect(page, `ch${c}-polarity`, row.b);
      break;
    case 8: await page.getByTestId(`ch${c}-run-add`).click(); break;
    case 9:
      await setSelect(page, `ch${c}-run-${row.index}-type`, row.a);
      await setText(page, `ch${c}-run-${row.index}-count`, String(row.b));
      break;
    case 10: await page.getByTestId(`ch${c}-run-${row.index}-del`).click(); break;
    case 12:
      await page.getByTestId(`ch${c}-paint-from`).fill(typed[0]);
      await page.getByTestId(`ch${c}-paint-to`).fill(typed[1]);
      await page.getByTestId(row.c === 1 ? `ch${c}-paint-high` : `ch${c}-paint-low`).click();
      break;
    case 16:
    case 17: {
      const id = row.code === 16 ? "key" : "name";
      const el = page.getByTestId(id);
      await el.fill(Buffer.from(row.text_hex, "hex").toString("utf8"));
      await el.press("Enter");
      break;
    }
    default: throw new Error(`no control for operation code ${row.code}`);
  }
}
