/*
 * Minimal macOS CoreMIDI SysEx sender for OWL devices (no third-party deps).
 *
 * Build: cc -O2 Tools/syxsend.c -framework CoreMIDI -framework CoreFoundation -o syxsend
 *   syxsend -l                          list MIDI destinations
 *   syxsend -d NAME -bootloader         send F0 7D 52 7E F7 (enter bootloader) to NAME
 *   syxsend -d NAME [-delay MS] FILE    send every F0..F7 message in FILE to NAME
 * NAME matches a destination whose display name contains NAME (first match).
 * Default delay between messages is 20 ms, as in FirmwareSender (DEFAULT_BLOCK_DELAY).
 */
#include <CoreMIDI/CoreMIDI.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void name_of(MIDIEndpointRef e, char *buf, size_t n) {
  CFStringRef s = NULL;
  buf[0] = 0;
  if (MIDIObjectGetStringProperty(e, kMIDIPropertyDisplayName, &s) == noErr && s) {
    CFStringGetCString(s, buf, n, kCFStringEncodingUTF8);
    CFRelease(s);
  }
}

static void send_msg(MIDIPortRef port, MIDIEndpointRef dst, const Byte *m, size_t len) {
  Byte buf[1024];
  MIDIPacketList *pl = (MIDIPacketList *)buf;
  MIDIPacket *p = MIDIPacketListInit(pl);
  p = MIDIPacketListAdd(pl, sizeof(buf), p, 0, len, m);
  if (!p || MIDISend(port, dst, pl) != noErr) { fprintf(stderr, "MIDISend failed\n"); exit(1); }
}

int main(int argc, char **argv) {
  const char *want = NULL, *file = NULL; int list = 0, boot = 0, delay = 20;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "-l")) list = 1;
    else if (!strcmp(argv[i], "-d") && i + 1 < argc) want = argv[++i];
    else if (!strcmp(argv[i], "-delay") && i + 1 < argc) delay = atoi(argv[++i]);
    else if (!strcmp(argv[i], "-bootloader")) boot = 1;
    else file = argv[i];
  }
  ItemCount n = MIDIGetNumberOfDestinations();
  MIDIEndpointRef dst = 0; char nm[256];
  for (ItemCount i = 0; i < n; i++) {
    MIDIEndpointRef e = MIDIGetDestination(i);
    name_of(e, nm, sizeof nm);
    if (list) printf("%lu: %s\n", (unsigned long)i, nm);
    if (want && !dst && strstr(nm, want)) dst = e;
  }
  if (list) return 0;
  if (!want || (!boot && !file)) { fprintf(stderr, "usage: see header of syxsend.c\n"); return 2; }
  if (!dst) { fprintf(stderr, "no MIDI destination matching '%s'\n", want); return 1; }
  name_of(dst, nm, sizeof nm);
  MIDIClientRef client; MIDIPortRef port;
  MIDIClientCreate(CFSTR("syxsend"), NULL, NULL, &client);
  MIDIOutputPortCreate(client, CFSTR("out"), &port);
  if (boot) {
    const Byte m[] = {0xF0, 0x7D, 0x52, 0x7E, 0xF7};
    send_msg(port, dst, m, sizeof m);
    printf("sent bootloader request to '%s'\n", nm);
    usleep(200 * 1000);
    return 0;
  }
  FILE *f = fopen(file, "rb"); if (!f) { perror(file); return 1; }
  fseek(f, 0, SEEK_END); long sz = ftell(f); rewind(f);
  Byte *d = malloc(sz); if (fread(d, 1, sz, f) != (size_t)sz) { perror("read"); return 1; } fclose(f);
  int count = 0, total = 0;
  for (long i = 0; i < sz; i++) if (d[i] == 0xF0) total++;
  for (long i = 0; i < sz;) {
    if (d[i] != 0xF0) { fprintf(stderr, "bad framing at %ld\n", i); return 1; }
    long j = i; while (j < sz && d[j] != 0xF7) j++;
    if (j >= sz) { fprintf(stderr, "missing F7\n"); return 1; }
    send_msg(port, dst, d + i, j - i + 1);
    if (++count % 100 == 0 || count == total) { printf("\r%d/%d messages", count, total); fflush(stdout); }
    usleep(delay * 1000);
    i = j + 1;
  }
  printf("\nsent %s to '%s'\n", file, nm);
  usleep(500 * 1000); /* let CoreMIDI drain */
  return 0;
}
