/*
 * Host-side check of an OWL firmware .syx against the MidiBootDaisy receive path.
 * Uses the real Source/sysex.c and Source/crc32.c; the upload/flash logic is a
 * line-for-line copy of Source/FirmwareLoader.hpp handleFirmwareUpload() and
 * MidiBootDaisy/Src/MidiBoot.cpp handleSysEx()/handleFirmwareFlashCommand().
 *
 * Build: cc -O2 -DOWL_ARCH_H7 -I../Source verify_syx.c ../Source/sysex.c ../Source/crc32.c -o verify_syx
 * Usage: verify_syx FILE.syx EXPECTED_HW_ID [FILE.bin]
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sysex.h"
#include "crc32.h"
#include "FirmwareHeader.h"

#define MIDI_SYSEX_MANUFACTURER 0x7d
#define MIDI_SYSEX_OMNI_DEVICE  0x52
#define SYSEX_FIRMWARE_UPLOAD   0x10
#define SYSEX_FIRMWARE_FLASH    0x13
#define MAX_SYSEX_PAYLOAD_SIZE  (1 * 1024 * 1024) /* device.h, non-USE_BKPSRAM path */
#define FIRMWARE_STORAGE_SIZE   (512 * 1024)      /* boot.ld APPLICATION */

static uint8_t extram[4 * 1024 * 1024];
static uint16_t packageIndex; static uint8_t *buffer; static uint32_t size, idx_, crc; static int ready;
static int flashed; static uint32_t stored_header_crc; static uint32_t hwid;

static int fail(const char *m) { printf("BOOTLOADER ERROR: %s\n", m); exit(1); }
static uint32_t decodeInt(uint8_t *data) {
  uint8_t buf[4]; sysex_to_data(data, buf, 5);
  return buf[3] | (buf[2] << 8L) | (buf[1] << 16L) | ((uint32_t)buf[0] << 24L);
}
static void clear(void) { buffer = NULL; idx_ = 0; packageIndex = 0; ready = 0; crc = -1; }

static int32_t handleFirmwareUpload(uint8_t *data, uint16_t length) {
  uint16_t offset = 3;
  uint16_t idx = decodeInt(data + offset);
  offset += 5;
  if (idx == 0) {
    clear();
    if (length < 3 + 5 + 5) fail("Invalid SysEx package");
    size = decodeInt(data + offset);
    if (size > MAX_SYSEX_PAYLOAD_SIZE) fail("SysEx too big");
    buffer = extram;
    return 0;
  }
  if (++packageIndex != idx) fail("SysEx package out of sequence");
  int len = floor((length - offset) * 7 / 8.0f);
  if (idx_ + len <= size) {
    int l = sysex_to_data(data + offset, buffer + idx_, length - offset); /* uint8_t len! */
    idx_ += l; return 0;
  } else if (idx_ == size) {
    crc = crc32(buffer, size, 0);
    uint32_t checksum = decodeInt(data + length - 5);
    if (crc != checksum) fail("Invalid SysEx checksum");
    ready = 1; return idx_;
  }
  fail("Invalid SysEx size"); return -1;
}

static void handleFirmwareFlashCommand(uint8_t *data, uint16_t sz) {
  if (!(ready && sz == 5)) fail("Invalid FLASH command");
  uint32_t checksum = decodeInt(data);
  if (checksum != crc) fail("Invalid FLASH checksum");
  struct FirmwareHeader *h = (struct FirmwareHeader *)buffer;
  if (!(h->magic == HEADER_MAGIC && h->checksum == HEADER_CHECKSUM_PLACEHOLDER)) fail("Invalid firmware header");
  if (h->hardware_id != hwid) fail("Invalid hardware ID");
  if (size > FIRMWARE_STORAGE_SIZE) fail("Firmware too big");
  h->checksum = 0xFFFFFFFF;
  stored_header_crc = crc32((void *)h, h->header_size - 4, 0);
  h->checksum = HEADER_CHECKSUM_PLACEHOLDER; /* restore for later comparison */
  flashed = 1;
}

static void handleSysEx(uint8_t *data, uint16_t sz) { /* data starts at F0 */
  if (sz < 5 || data[1] != MIDI_SYSEX_MANUFACTURER) fail("bad manufacturer");
  if (data[2] != MIDI_SYSEX_OMNI_DEVICE) fail("not omni device");
  switch (data[3]) {
  case SYSEX_FIRMWARE_UPLOAD: if (handleFirmwareUpload(data + 1, sz - 2) < 0) fail("upload"); break;
  case SYSEX_FIRMWARE_FLASH: handleFirmwareFlashCommand(data + 4, sz - 5); break;
  default: fail("Invalid SysEx Message");
  }
}

int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "usage: %s FILE.syx HWID [FILE.bin]\n", argv[0]); return 2; }
  hwid = strtoul(argv[2], NULL, 0);
  FILE *f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
  uint8_t *s = malloc(n); fread(s, 1, n, f); fclose(f);
  int msgs = 0, maxlen = 0;
  for (long i = 0; i < n;) {
    if (s[i] != 0xF0) fail("missing F0");
    long j = i + 1; while (j < n && s[j] != 0xF7) { if (s[j] & 0x80) fail("8-bit byte"); j++; }
    if (j >= n) fail("missing F7");
    int len = j - i + 1; if (len > maxlen) maxlen = len;
    handleSysEx(s + i, len); msgs++; i = j + 1;
  }
  if (!flashed) fail("no FLASH command processed");
  struct FirmwareHeader *h = (struct FirmwareHeader *)buffer;
  printf("messages=%d max_msg=%d payload=%u crc32=0x%08x\n", msgs, maxlen, size, crc);
  printf("magic=0x%08x header_size=%u fw_version=0x%08x hw_id=0x%02x isr=0x%08x options=0x%x\n",
         h->magic, h->header_size, h->firmware_version, h->hardware_id, h->isr_vector_address, h->options);
  printf("sec0 itcm  [0x%08x..0x%08x) from 0x%08x\n", h->section_0_start, h->section_0_end, h->section_0_address);
  printf("sec1 dtcm  [0x%08x..0x%08x) from 0x%08x\n", h->section_1_start, h->section_1_end, h->section_1_address);
  printf("sec2 code  [0x%08x..0x%08x) from 0x%08x\n", h->section_2_start, h->section_2_end, h->section_2_address);
  printf("checksum field=0x%08x -> bootloader stores header crc 0x%08x\n", h->checksum, stored_header_crc);
  uint32_t *sec = &h->section_0_start;
  for (int k = 0; k < 3; k++, sec += 3) {
    uint32_t src = sec[2], len = sec[1] - sec[0];
    if (src < 0x90000000 || src + len > 0x90000000 + size) fail("relocation source outside image");
  }
  if (argc > 3) {
    FILE *b = fopen(argv[3], "rb"); fseek(b, 0, SEEK_END); long bn = ftell(b); rewind(b);
    uint8_t *bb = malloc(bn); fread(bb, 1, bn, b); fclose(b);
    if (bn != size || memcmp(bb, buffer, bn)) fail("decoded payload != .bin");
    printf("decoded payload matches %s byte-for-byte\n", argv[3]);
  }
  printf("OK: accepted by MidiBootDaisy logic for HARDWARE_ID 0x%02x\n", hwid);
  return 0;
}
