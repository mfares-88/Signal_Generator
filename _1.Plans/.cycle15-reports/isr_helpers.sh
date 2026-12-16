# Source this file. Helpers from plan 14 §8.
isr_code() {
  sed -n '/^bool IRAM_ATTR TableCkpGenerator::onAlarm/,/^}/p' |
  sed -E 's://.*$::; s/[[:space:]]+$//' | grep -v '^$'
}
isr_listing() {
  sym=$(xtensa-esp-elf-nm "$1" | awk '/onAlarm/{print $3}')
  xtensa-esp-elf-objdump -d --no-show-raw-insn --disassemble="$sym" "$1" | sed -n '/>:$/,$p' |
  sed -E 's/^ *[0-9a-f]+:[[:space:]]*//; s/<[^>]*>//g; s/\b(0x)?4[0-9a-f]{7}\b/ADDR/g'
}
