SCB for Windows 3.11
====================

Secure Codebook (SCB) mode file encryption, file-compatible with scb_file
from https://github.com/fbanfi90/scb: a file encrypted here with
max_count = c and max_hash = h decrypts with "scb_file dec c h key file",
and vice versa (same key file; only its first 16 bytes are used).

  SCBWIN.EXE   Windows 3.1x GUI
  SCBCLI.EXE   DOS command line:  SCBCLI enc|enc+|dec c h key in out

GUI
---
  sigma slider = max_count * 8 (counter bits, security)
  tau slider   = max_hash * 8  (hash bits, correctness), sigma + tau <= 128
                 The GUI shows sigma and tau in bits; SCBCLI and scb_file
                 take max_count and max_hash in bytes (sigma/8, tau/8).
  Verify       = enc+: decrypt in memory and count block errors
  New Key...   = create a random 16-byte key file; move the mouse until
                 the bar is full (positions and millisecond timings are
                 mixed with SHA-256 - Windows 3.1 has no secure random
                 source, so for high-value keys prefer a key made on a
                 modern system, e.g. head -c 16 /dev/urandom > SCB.KEY)
  Command line = SCBWIN [/E | /D] [input [key [output]]]

The window is 316 x 262 dialog units (about 555 x 470 pixels with the
standard 96 dpi fonts), so it fits 640 x 480, and it starts centered.

Output names (DOS 8.3 instead of scb_file's "file.enc_c_h"):
  encrypt  NAME.EXT -> NAME.Ech  (c, h as hex digits, e.g. TUX.E2E = 2, 14)
  decrypt  NAME.Ech -> NAME.DEC  (c and h are read back from the name)

Files are processed in memory, so the largest file depends on free
Windows memory (input + output + hash table, plus one more copy to verify).

Building
--------
In Visual Workbench (Windows):
  Project > Open... > SCBWIN.MAK, then Project > Build SCBWIN.EXE (Shift+F8).
  Release by default; Options > Project... > Debug for a CodeView build.
  CLI\SCBCLI.MAK is the DOS program (MS-DOS application project); it
  builds CLI\SCBCLI.EXE. It has its own folder because both projects
  compile the same sources with different options into the same .OBJ names.

From a DOS prompt (both programs):
  CD \PROJECTS\SCB
  C:\MSVC\BIN\MSVCVARS.BAT
  NMAKE                 (MAKEFILE: SCBWIN.EXE + SCBCLI.EXE, large model)
  NMAKE clean

Sources
-------
  SCBCORE.C   SCB mode, ported line by line from scb.c
  AES.C       AES-128, byte-oriented (16-bit safe)
  SHA256.C    SHA-256 for 16-byte messages
  HMAP.C      fixed-size hash map (replaces hashmap.c), huge memory
  SCBMEM.C    huge allocation for Win16 / DOS / other
  SCBWIN.*    GUI (dialog, custom progress / status / block-layout controls)
  SCBCLI.C    command line front end; also builds with gcc for testing

License
-------
  MIT, see LICENSE. Copyright (C) 2026 Fabio Banfi.
