# SCB for Windows 3.11

File encryption in **Secure Codebook (SCB) mode** for Windows for Workgroups 3.11, written in 16-bit C with Microsoft Visual C++ 1.0. It includes a Windows GUI (`SCBWIN.EXE`) and a DOS command-line tool (`SCBCLI.EXE`).

![SCB for Windows 3.11 after encrypting a file](SHOTS/7-DONE.PNG)

SCB is a semantically secure, length-preserving encryption mode built from AES-128 and SHA-256: the encrypted file is exactly as long as the original. It is described in the paper [IACR ePrint 2022/1702](https://eprint.iacr.org/2022/1702).

Files are compatible in both directions with `scb_file` from [fbanfi90/scb](https://github.com/fbanfi90/scb): a file encrypted here decrypts there with the same key and parameters, and the other way round.

## Features

- **Two parameters, shown live.** Sliders set σ (counter bits, security) and τ (hash bits, correctness), with σ + τ ≤ 128. The block layout and an analysis of the input file update as you move them: block count, whether the file is within the security bound, the error risk, and suggested parameters.
- **Verify.** Optionally decrypts the result in memory right after encrypting and reports any block errors.
- **New random key.** Builds a 16-byte key file from mouse movement and timings, mixed with SHA-256.
- **Parameters in the file name.** The output name records the parameters (`TUX.BMP` → `TUX.E3D` for σ = 24, τ = 104), so decryption picks them up automatically.
- **Window size.** Fits on a 640 × 480 screen and uses the 3-D look when `CTL3DV2.DLL` is installed.
- **DOS version.** `SCBCLI` takes the same arguments as `scb_file`.

## A session, step by step

<table>
<tr>
<td><img src="SHOTS/1-READY.PNG" alt="Main window at start"><br>1. Start: choose an input file and a key.</td>
<td><img src="SHOTS/2-INPUT.PNG" alt="Input file selected"><br>2. After choosing <code>TUX.BMP</code>, the analysis shows that σ = 16 is too small for this file.</td>
</tr>
<tr>
<td><img src="SHOTS/3-KEYGEN.PNG" alt="Collecting randomness for a new key"><br>3. <b>New Key...</b>: move the mouse to collect randomness.</td>
<td><img src="SHOTS/4-KEYOK.PNG" alt="Enough randomness collected"><br>4. Enough randomness collected: save the key.</td>
</tr>
<tr>
<td><img src="SHOTS/5-KEYSET.PNG" alt="Key file saved"><br>5. The key file is filled in.</td>
<td><img src="SHOTS/6-VERIFY.PNG" alt="Encrypting and verifying"><br>6. With the suggested σ = 24, τ = 104: encrypt, then verify.</td>
</tr>
<tr>
<td><img src="SHOTS/7-DONE.PNG" alt="Encryption finished"><br>7. Done: <code>TUX.E3D</code> written, with no block errors.</td>
<td></td>
</tr>
</table>

## Parameters

| | GUI | `SCBCLI` / `scb_file` |
|---|---|---|
| Counter (security) | σ in bits: 8, 16, ..., 120 | `max_count` = σ / 8, in bytes |
| Hash (correctness) | τ in bits: 8, 16, ..., 120 | `max_hash` = τ / 8, in bytes |

σ + τ is at most 128 bits (one AES block). As a rule of thumb, σ bounds the file size that is encrypted securely (2^σ bytes, so 64 KB for σ = 16 and 16 MB for σ = 24), and τ sets the probability that a block fails to decrypt. **Maximize hash bits** keeps τ = 128 − σ.

Output names use DOS 8.3 names instead of `scb_file`'s `file.enc_c_h`:

```
encrypt   NAME.EXT -> NAME.Ech   (c, h = max_count, max_hash as hex digits)
decrypt   NAME.Ech -> NAME.DEC
```

## Command line

```
SCBWIN [/E | /D] [input [key [output]]]
SCBCLI enc|enc+|dec max_count max_hash key_file in_file out_file
```

`enc+` encrypts and then counts decryption errors, like **Verify** in the GUI. Only the first 16 bytes of the key file are used.

## Building

Requires Microsoft Visual C++ 1.0 on Windows 3.1x / Windows for Workgroups 3.11 (it runs fine in DOSBox-X).

**Visual Workbench:**
- GUI: **Project > Open...** `SCBWIN.MAK`, then **Project > Build SCBWIN.EXE**.
- DOS tool: open `CLI\SCBCLI.MAK` instead. It builds in its own folder because both programs compile the same sources with different options.

**NMAKE, from a DOS prompt** (builds both programs):

```
C:\MSVC\BIN\MSVCVARS.BAT
NMAKE
```

## Source files

| File | Contents |
|---|---|
| `SCBCORE.C` | SCB mode, ported from `scb.c` |
| `AES.C` | AES-128, byte-oriented (16-bit safe) |
| `SHA256.C` | SHA-256 |
| `HMAP.C` | Fixed-size hash map in huge memory |
| `SCBMEM.C` | Huge memory allocation for Win16 and DOS |
| `SCBWIN.*` | Windows GUI: dialog, resources, custom controls |
| `SCBCLI.C` | DOS command-line front end (also builds with gcc) |

`README.TXT` has the same information in plain text, for reading in Windows 3.1 Notepad.

## Notes

- Files are processed in memory, so the largest file depends on free Windows memory: input + output + hash table, plus one more copy to verify.
- Windows 3.1 has no secure random number source. For keys that protect anything valuable, make the key on a modern system, for example `head -c 16 /dev/urandom > SCB.KEY`.

## License

[MIT](LICENSE). Copyright (C) 2026 Fabio Banfi.
