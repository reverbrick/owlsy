/*
 * Minimal macOS CoreMIDI probe: send MIDI to a device and print what it sends back.
 * No third-party dependencies (same approach as syxsend.c).
 *
 * Build: cc -O2 Tools/midiprobe.c -framework CoreMIDI -framework CoreFoundation -o midiprobe
 *
 *   midiprobe -l                       list sources and destinations (with unique IDs)
 *   midiprobe -d NAME [-s NAME] SCRIPT...
 *
 * NAME matches the first endpoint whose display name contains NAME (-s defaults to -d).
 * SCRIPT is a sequence of steps, executed in order while listening on the source:
 *   send HH HH ...    send one MIDI message (hex bytes, e.g. "send 90 3C 64")
 *   wait MS           keep listening for MS milliseconds
 * Received messages are printed with a millisecond timestamp; OWL SysEx (F0 7D ...)
 * is also shown as text.
 */
#include <CoreMIDI/CoreMIDI.h>
#include <mach/mach_time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static uint64_t t0;
static double ms_now(void) {
  static mach_timebase_info_data_t tb;
  if (!tb.denom) mach_timebase_info(&tb);
  return (double)(mach_absolute_time() - t0) * tb.numer / tb.denom / 1e6;
}

static void name_of(MIDIEndpointRef e, char *buf, size_t n) {
  CFStringRef s = NULL;
  buf[0] = 0;
  if (MIDIObjectGetStringProperty(e, kMIDIPropertyDisplayName, &s) == noErr && s) {
    CFStringGetCString(s, buf, n, kCFStringEncodingUTF8);
    CFRelease(s);
  }
}

static void print_msg(const Byte *d, size_t n) {
  printf("%9.1f ms  <-", ms_now());
  for (size_t i = 0; i < n && i < 48; i++) printf(" %02X", d[i]);
  if (n > 48) printf(" ... (%zu bytes)", n);
  if (n > 4 && d[0] == 0xF0 && d[1] == 0x7D) {
    printf("   [OWL cmd 0x%02X] \"", d[3]);
    for (size_t i = 4; i < n - 1; i++) putchar(d[i] >= 0x20 && d[i] < 0x7F ? d[i] : '.');
    printf("\"");
  }
  printf("\n");
  fflush(stdout);
}

/* Reassemble messages (SysEx may span packets) */
static Byte sx[8192]; static size_t sxn;
static void on_bytes(const Byte *d, size_t n) {
  for (size_t i = 0; i < n; i++) {
    Byte b = d[i];
    if (b == 0xF0) { sxn = 0; sx[sxn++] = b; continue; }
    if (sxn) {
      if (sxn < sizeof sx) sx[sxn++] = b;
      if (b == 0xF7) { print_msg(sx, sxn); sxn = 0; }
      continue;
    }
    if (b >= 0xF8) { print_msg(&b, 1); continue; }
    if (b & 0x80) {
      int len = ((b & 0xF0) == 0xC0 || (b & 0xF0) == 0xD0) ? 2 : 3;
      if (b >= 0xF0) len = (b == 0xF1 || b == 0xF3) ? 2 : (b == 0xF2 ? 3 : 1);
      if (i + len <= n) { print_msg(d + i, len); i += len - 1; }
    }
  }
}

static void read_proc(const MIDIPacketList *pl, void *a, void *b) {
  (void)a; (void)b;
  const MIDIPacket *p = &pl->packet[0];
  for (UInt32 i = 0; i < pl->numPackets; i++) { on_bytes(p->data, p->length); p = MIDIPacketNext(p); }
}

static MIDIEndpointRef find(int src, const char *want) {
  ItemCount n = src ? MIDIGetNumberOfSources() : MIDIGetNumberOfDestinations();
  char nm[256];
  for (ItemCount i = 0; i < n; i++) {
    MIDIEndpointRef e = src ? MIDIGetSource(i) : MIDIGetDestination(i);
    name_of(e, nm, sizeof nm);
    if (strstr(nm, want)) return e;
  }
  return 0;
}

int main(int argc, char **argv) {
  t0 = mach_absolute_time();
  const char *dname = NULL, *sname = NULL; int argi = 1;
  if (argc > 1 && !strcmp(argv[1], "-l")) {
    char nm[256]; SInt32 uid;
    for (ItemCount i = 0; i < MIDIGetNumberOfSources(); i++) {
      MIDIEndpointRef e = MIDIGetSource(i); name_of(e, nm, sizeof nm);
      MIDIObjectGetIntegerProperty(e, kMIDIPropertyUniqueID, &uid);
      printf("source %lu: %s (uid %d)\n", (unsigned long)i, nm, (int)uid);
    }
    for (ItemCount i = 0; i < MIDIGetNumberOfDestinations(); i++) {
      MIDIEndpointRef e = MIDIGetDestination(i); name_of(e, nm, sizeof nm);
      MIDIObjectGetIntegerProperty(e, kMIDIPropertyUniqueID, &uid);
      printf("dest   %lu: %s (uid %d)\n", (unsigned long)i, nm, (int)uid);
    }
    return 0;
  }
  for (; argi < argc; argi++) {
    if (!strcmp(argv[argi], "-d") && argi + 1 < argc) dname = argv[++argi];
    else if (!strcmp(argv[argi], "-s") && argi + 1 < argc) sname = argv[++argi];
    else break;
  }
  if (!dname) { fprintf(stderr, "usage: see header of midiprobe.c\n"); return 2; }
  if (!sname) sname = dname;
  MIDIEndpointRef dst = find(0, dname), src = find(1, sname);
  if (!dst) { fprintf(stderr, "no destination matching '%s'\n", dname); return 1; }
  MIDIClientRef client; MIDIPortRef out, in;
  MIDIClientCreate(CFSTR("midiprobe"), NULL, NULL, &client);
  MIDIOutputPortCreate(client, CFSTR("out"), &out);
  if (src) {
    MIDIInputPortCreate(client, CFSTR("in"), read_proc, NULL, &in);
    MIDIPortConnectSource(in, src, NULL);
  } else fprintf(stderr, "warning: no source matching '%s', not listening\n", sname);
  char nm[256]; name_of(dst, nm, sizeof nm);
  printf("dest '%s'", nm);
  if (src) { name_of(src, nm, sizeof nm); printf(", listening on '%s'", nm); }
  printf("\n");
  for (int i = argi; i < argc; i++) {
    if (!strcmp(argv[i], "wait") && i + 1 < argc) {
      int ms = atoi(argv[++i]);
      CFRunLoopRunInMode(kCFRunLoopDefaultMode, ms / 1000.0, false);
    } else if (!strcmp(argv[i], "send")) {
      Byte m[512]; size_t n = 0;
      while (i + 1 < argc && strcmp(argv[i + 1], "send") && strcmp(argv[i + 1], "wait") && n < sizeof m)
        m[n++] = (Byte)strtoul(argv[++i], NULL, 16);
      Byte buf[1024]; MIDIPacketList *pl = (MIDIPacketList *)buf;
      MIDIPacket *p = MIDIPacketListInit(pl);
      p = MIDIPacketListAdd(pl, sizeof buf, p, 0, n, m);
      printf("%9.1f ms  ->", ms_now());
      for (size_t k = 0; k < n; k++) printf(" %02X", m[k]);
      printf("\n");
      if (!p || MIDISend(out, dst, pl) != noErr) { fprintf(stderr, "MIDISend failed\n"); return 1; }
    } else { fprintf(stderr, "unknown step '%s'\n", argv[i]); return 2; }
  }
  CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
  return 0;
}
