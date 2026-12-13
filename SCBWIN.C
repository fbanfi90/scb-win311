/* SCBWIN.C - SCB for Windows 3.11: GUI front end for the SCB core.
 *
 * The main window is a dialog box with its own window class ("ScbMain"),
 * so it gets an icon and a menu but keeps dialog keyboard navigation.
 * Three small custom controls are drawn by hand, since Windows 3.1 has
 * no common controls: a progress bar, a status badge and the 128-bit
 * block layout display.  CTL3D (3-D look) is used if CTL3DV2.DLL is
 * present, loaded at run time so the program also works without it.
 *
 * Long operations run in the foreground, yielding to Windows every few
 * blocks (PeekMessage loop) so the UI keeps painting and Stop works.
 */
#include <windows.h>
#include <commdlg.h>
#include <toolhelp.h>
#include <string.h>
#include "scbwin.h"
#include "scbcore.h"
#include "sha256.h"

#define PM_SETPOS      (WM_USER + 1)    /* progress: wParam = 0..1000 */
#define BM_SETSTATE_   (WM_USER + 1)    /* badge: wParam = BADGE_* */
#define LM_SETPARAMS   (WM_USER + 1)    /* layout: wParam = mc, lParam = mh */

#define BADGE_IDLE 0
#define BADGE_BUSY 1
#define BADGE_OK   2
#define BADGE_WARN 3
#define BADGE_ERR  4

/* Rated text (Analysis lines): the part between two \1 characters is
 * drawn in the rating's colour, e.g. "Security: \1SECURE\1 (...)". */
#define RM_SETLEVEL    (WM_USER + 1)    /* rated text: wParam = RATE_* */
#define RATE_NONE  0
#define RATE_GOOD  1    /* dark green */
#define RATE_MED   2    /* dark yellow: Windows' 20 standard colours have
                         * no orange, so orange would not show as orange */
#define RATE_BAD   3    /* dark red */

/* Error risk 2^e: HIGH above 2^-20 (one in a million), MEDIUM down to
 * 2^-40 (one in a trillion), LOW below that. */
#define RISK_HIGH  (-20)
#define RISK_MED   (-40)

#define PATHLEN 144
#define IOCHUNK 32768u

BOOL CALLBACK _export MainDlgProc(HWND, UINT, WPARAM, LPARAM);
BOOL CALLBACK _export AboutDlgProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK _export ProgressWndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK _export BadgeWndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK _export LayoutWndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK _export RatedWndProc(HWND, UINT, WPARAM, LPARAM);
BOOL CALLBACK _export KeyDlgProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK _export EntropyWndProc(HWND, UINT, WPARAM, LPARAM);

static HINSTANCE g_hInst;
static HWND      g_hDlg;
static HFONT     g_hSymFont;
static HBRUSH    g_hbrFace;

static int  g_mc = 2;           /* sigma / 8 */
static int  g_mh = 14;          /* tau / 8 */
static BOOL g_encrypt = TRUE;
static BOOL g_outAuto = TRUE;   /* output name follows input/params */
static BOOL g_settingOut;       /* we are changing IDC_OUTPUT ourselves */
static BOOL g_outAsked;         /* overwriting IDC_OUTPUT was confirmed in
                                 * the Save dialog: don't ask again */
static long g_inSize = -1;      /* size of input file, -1 = unknown */

static BOOL g_busy, g_cancel, g_exitAfter;
static u32  g_pBase, g_pSpan;   /* current progress stage (of 1000) */
static int  g_pLast = -1;

/* ---- CTL3D, loaded dynamically ------------------------------------------ */

typedef BOOL (WINAPI *C3D_INST)(HINSTANCE);
typedef BOOL (WINAPI *C3D_DLG)(HWND, WORD);
typedef BOOL (WINAPI *C3D_VOID)(void);

static HINSTANCE g_hCtl3d;
static C3D_INST  pCtl3dRegister, pCtl3dAutoSubclass, pCtl3dUnregister;
static C3D_DLG   pCtl3dSubclassDlgEx;
static C3D_VOID  pCtl3dColorChange, pCtl3dUnAutoSubclass;

static void ctl3d_init(void)
{
    UINT old = SetErrorMode(SEM_NOOPENFILEERRORBOX);
    g_hCtl3d = LoadLibrary("CTL3DV2.DLL");
    SetErrorMode(old);
    if ((UINT)g_hCtl3d < 32)
    {
        g_hCtl3d = NULL;
        return;
    }
    pCtl3dRegister = (C3D_INST)GetProcAddress(g_hCtl3d, "Ctl3dRegister");
    pCtl3dAutoSubclass = (C3D_INST)GetProcAddress(g_hCtl3d,
                                                  "Ctl3dAutoSubclass");
    pCtl3dUnregister = (C3D_INST)GetProcAddress(g_hCtl3d, "Ctl3dUnregister");
    pCtl3dSubclassDlgEx = (C3D_DLG)GetProcAddress(g_hCtl3d,
                                                  "Ctl3dSubclassDlgEx");
    pCtl3dColorChange = (C3D_VOID)GetProcAddress(g_hCtl3d,
                                                 "Ctl3dColorChange");
    pCtl3dUnAutoSubclass = (C3D_VOID)GetProcAddress(g_hCtl3d,
                                                    "Ctl3dUnAutoSubclass");
    if (pCtl3dRegister == NULL || pCtl3dAutoSubclass == NULL ||
        pCtl3dUnregister == NULL || pCtl3dSubclassDlgEx == NULL ||
        !pCtl3dRegister(g_hInst))
    {
        FreeLibrary(g_hCtl3d);
        g_hCtl3d = NULL;
        return;
    }
    pCtl3dAutoSubclass(g_hInst);    /* common dialogs, About box */
}

static void ctl3d_done(void)
{
    if (g_hCtl3d != NULL)
    {
        pCtl3dUnregister(g_hInst);
        FreeLibrary(g_hCtl3d);
        g_hCtl3d = NULL;
    }
}

/* ---- Small helpers --------------------------------------------------------- */

/* 1234567 -> "1,234,567" */
static void fmt_num(char *buf, u32 n)
{
    char tmp[16];
    int len, i, j;

    wsprintf(tmp, "%lu", n);
    len = lstrlen(tmp);
    for (i = 0, j = 0; i < len; ++i)
    {
        if (i > 0 && (len - i) % 3 == 0)
            buf[j++] = ',';
        buf[j++] = tmp[i];
    }
    buf[j] = '\0';
}

/* 2^bits bytes in friendly units */
static void fmt_pow2(char *buf, int bits)
{
    if (bits < 10)
        wsprintf(buf, "%d bytes", 1 << bits);
    else if (bits < 20)
        wsprintf(buf, "%d KB", 1 << (bits - 10));
    else if (bits < 30)
        wsprintf(buf, "%d MB", 1 << (bits - 20));
    else if (bits < 40)
        wsprintf(buf, "%d GB", 1 << (bits - 30));
    else
        wsprintf(buf, "2^%d bytes", bits);
}

/* 75166 -> "73.4 KB" (KB, MB or GB, one decimal) */
static void fmt_size(char *buf, u32 n)
{
    static const char *unit[] = { "KB", "MB", "GB" };
    u32 div = 1024, q, tenths;
    int u = 0;

    while (u < 2 && n >= div * 1024)
    {
        div *= 1024;
        ++u;
    }
    q = n / (div / 1024);               /* n in 1/1024ths of the unit */
    tenths = (q * 10 + 512) / 1024;
    wsprintf(buf, "%lu.%lu %s", tenths / 10, tenths % 10, (LPSTR)unit[u]);
}

/* Error risk 2^e as text: "2^-79", or "< 2^-99" when tiny. */
static void fmt_risk(char *buf, int e)
{
    if (e < -99)
        lstrcpy(buf, "< 2^-99");
    else
        wsprintf(buf, "2^%d", e);
}

/* SCB is secure for files up to 2^sigma bytes (no shift past 31 bits).
 * Same test as scb_file. */
static BOOL is_secure(u32 len, int mc)
{
    return 8 * mc >= 32 || len <= ((u32)1 << (8 * mc));
}

/* smallest k with 2^k >= n */
static int log2ceil(u32 n)
{
    int k = 0;
    while (k < 32 && ((u32)1 << k) < n)
        ++k;
    return k;
}

/* Error risk 2^e for a file of about 2^lb blocks: two blocks collide in
 * their tau hash bits with chance about blocks^2 / 2^(tau + 1). */
static int risk_exp(int lb, int mh)
{
    return 2 * lb - 8 * mh - 1;
}

/* The rating shown for an error risk 2^e. */
static int risk_level(int e)
{
    return e > RISK_HIGH ? RATE_BAD : e > RISK_MED ? RATE_MED : RATE_GOOD;
}

/* Two-line detail text under the status badge. */
static void set_info(LPCSTR s)
{
    SetDlgItemText(g_hDlg, IDC_INFO, s);
}

/* File name part of a path. */
static LPSTR base_name(LPSTR path)
{
    LPSTR p, b = path;
    for (p = path; *p; ++p)
        if (*p == '\\' || *p == ':' || *p == '/')
            b = p + 1;
    return b;
}

static void set_badge(int state, LPCSTR text)
{
    HWND h = GetDlgItem(g_hDlg, IDC_BADGE);
    SendMessage(h, BM_SETSTATE_, state, 0);
    SetWindowText(h, text);
    InvalidateRect(h, NULL, TRUE);
    UpdateWindow(h);
}

static void set_progress(int pos)
{
    if (pos != g_pLast)
    {
        g_pLast = pos;
        SendDlgItemMessage(g_hDlg, IDC_PROGRESS, PM_SETPOS, pos, 0);
    }
}

static BOOL get_path(int id, char *buf)
{
    char *p;
    GetDlgItemText(g_hDlg, id, buf, PATHLEN);
    /* trim spaces */
    p = buf + lstrlen(buf);
    while (p > buf && p[-1] == ' ')
        *--p = '\0';
    p = buf;
    while (*p == ' ')
        ++p;
    if (p != buf)
        lstrcpy(buf, p);
    return buf[0] != '\0';
}

static BOOL file_exists(LPCSTR path)
{
    OFSTRUCT of;
    return OpenFile(path, &of, OF_EXIST) != HFILE_ERROR;
}

/* Pointer to the extension (after the '.') of the file name, or NULL. */
static char *find_ext(char *path)
{
    char *dot = NULL;
    char *p;
    for (p = path; *p; ++p)
    {
        if (*p == '.')
            dot = p;
        else if (*p == '\\' || *p == ':' || *p == '/')
            dot = NULL;
    }
    return dot ? dot + 1 : NULL;
}

static int hexval(char c)
{
    if (c >= '1' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

/* ---- Progress pump --------------------------------------------------------- */

static void pump_messages(void)
{
    MSG msg;
    while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
    {
        if (msg.message == WM_QUIT)
        {
            PostQuitMessage((int)msg.wParam);
            g_cancel = TRUE;
            break;
        }
        if (g_hDlg == NULL || !IsDialogMessage(g_hDlg, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
}

static void stage(u32 base, u32 span)
{
    g_pBase = base;
    g_pSpan = span;
    set_progress((int)base);
}

static int progress_cb(void *user, u32 done, u32 total)
{
    (void)user;
    if (total != 0)
        set_progress((int)(g_pBase + done * g_pSpan / total));
    pump_messages();
    return g_cancel;
}

/* ---- Parameter / analysis display ------------------------------------------ */

static void update_output_name(void)
{
    char in[PATHLEN], out[PATHLEN + 8];
    char *ext;

    if (!g_outAuto || !get_path(IDC_INPUT, in))
        return;
    lstrcpy(out, in);
    ext = find_ext(out);
    if (ext != NULL)
        ext[-1] = '\0';
    if (g_encrypt)
        wsprintf(out + lstrlen(out), ".E%X%X", g_mc, g_mh);
    else
        lstrcat(out, ".DEC");
    g_settingOut = TRUE;
    SetDlgItemText(g_hDlg, IDC_OUTPUT, out);
    g_settingOut = FALSE;
    g_outAsked = FALSE;
}

/* "Repeated blocks: 123 of 4,567 (2.6%)" after a run. */
static void show_repeats(const scb_stats *st)
{
    char buf[96], n1[16], n2[16];
    u32 permille;

    if (st == NULL)
    {
        SetDlgItemText(g_hDlg, IDC_AN_REP, "Repeated blocks: (run to see)");
        return;
    }
    fmt_num(n1, st->repeats);
    fmt_num(n2, st->blocks);
    permille = st->blocks ? (st->repeats * 1000UL + st->blocks / 2) /
                            st->blocks : 0;
    wsprintf(buf, "Repeated blocks: %s of %s (%lu.%lu%%)", (LPSTR)n1,
             (LPSTR)n2, permille / 10, permille % 10);
    SetDlgItemText(g_hDlg, IDC_AN_REP, buf);
}

static void set_rated(int id, int level, LPCSTR text)
{
    HWND hwnd = GetDlgItem(g_hDlg, id);

    SendMessage(hwnd, RM_SETLEVEL, (WPARAM)level, 0);
    SetWindowText(hwnd, text);
}

static void update_analysis(void)
{
    char buf[96], num[16], num2[16];
    u32 len, blocks;
    int lb, e, rec, level;
    BOOL secure;

    show_repeats(NULL);
    if (g_inSize < 0)
    {
        SetDlgItemText(g_hDlg, IDC_AN_SIZE, "File size: (no input file)");
        SetDlgItemText(g_hDlg, IDC_AN_BLOCKS, "Blocks: -");
        set_rated(IDC_AN_SEC, RATE_NONE, "Security: -");
        set_rated(IDC_AN_COR, RATE_NONE, "Error risk: -");
        SetDlgItemText(g_hDlg, IDC_AN_REC, "Suggested: -");
        return;
    }
    len = (u32)g_inSize;
    blocks = (len + 15) / 16;
    lb = log2ceil(blocks);

    fmt_num(num, len);
    if (len < 1024)
        wsprintf(buf, "File size: %s bytes", (LPSTR)num);
    else
    {
        fmt_size(num2, len);
        wsprintf(buf, "File size: %s bytes (%s)", (LPSTR)num, (LPSTR)num2);
    }
    SetDlgItemText(g_hDlg, IDC_AN_SIZE, buf);

    fmt_num(num, blocks);
    wsprintf(buf, "Blocks: %s  (about 2^%d)", (LPSTR)num, lb);
    SetDlgItemText(g_hDlg, IDC_AN_BLOCKS, buf);

    if (len < 16)
        set_rated(IDC_AN_SEC, RATE_NONE,
                  "Security: file too short (< 16 bytes)");
    else
    {
        secure = is_secure(len, g_mc);
        fmt_pow2(num2, 8 * g_mc);
        wsprintf(buf, secure ? "Security: \1SECURE\1 (file <= %s)" :
                               "Security: \1INSECURE\1 (file > %s)",
                 (LPSTR)num2);
        set_rated(IDC_AN_SEC, secure ? RATE_GOOD : RATE_BAD, buf);
    }

    /* Collision chance among blocks ~ blocks^2 / 2^(tau + 1) */
    e = risk_exp(lb, g_mh);
    level = risk_level(e);
    if (e >= 0)
        lstrcpy(num2, "errors likely");
    else
    {
        lstrcpy(num2, "about ");
        fmt_risk(num2 + 6, e);
    }
    wsprintf(buf, "Error risk: \1%s\1 (%s)",
             (LPSTR)(level == RATE_BAD ? "HIGH" :
                     level == RATE_MED ? "MEDIUM" : "LOW"),
             (LPSTR)num2);
    set_rated(IDC_AN_COR, level, buf);

    /* sigma >= log(file size), rounded up to whole bytes; tau = rest */
    rec = (log2ceil(len) + 7) / 8;
    if (rec < 1)
        rec = 1;
    if (rec > 15)
        rec = 15;
    wsprintf(buf, "Suggested: sigma %d, tau %d", 8 * rec, 8 * (16 - rec));
    SetDlgItemText(g_hDlg, IDC_AN_REC, buf);
}

static void update_params(void)
{
    char buf[96], sz[24], risk[24];
    int e;
    BOOL maxTau = IsDlgButtonChecked(g_hDlg, IDC_MAXTAU);

    if (maxTau)
        g_mh = 16 - g_mc;

    SetScrollPos(GetDlgItem(g_hDlg, IDC_SIGMA), SB_CTL, g_mc, TRUE);
    SetScrollPos(GetDlgItem(g_hDlg, IDC_TAU), SB_CTL, g_mh, TRUE);

    wsprintf(buf, "= %d bits (%d byte%s)", 8 * g_mc, g_mc,
             (LPSTR)(g_mc == 1 ? "" : "s"));
    SetDlgItemText(g_hDlg, IDC_SIGMA_VAL, buf);
    wsprintf(buf, "= %d bits (%d byte%s)", 8 * g_mh, g_mh,
             (LPSTR)(g_mh == 1 ? "" : "s"));
    SetDlgItemText(g_hDlg, IDC_TAU_VAL, buf);

    /* Error risk for the largest file sigma covers (2^sigma bytes =
     * 2^(sigma - 4) blocks): the worst case for any secure file. */
    e = risk_exp(8 * g_mc - 4, g_mh);
    fmt_pow2(sz, 8 * g_mc);
    if (e >= 0)
        lstrcpy(risk, "errors likely");
    else
    {
        lstrcpy(risk, "error risk ");
        fmt_risk(risk + 11, e);
    }
    wsprintf(buf, "sigma = security (files up to %s), "
             "tau = correctness (%s).", (LPSTR)sz, (LPSTR)risk);
    SetDlgItemText(g_hDlg, IDC_SIGMA_DESC, buf);

    wsprintf(buf, "Used: %d of 128 bits (%d zero)", 8 * (g_mc + g_mh),
             128 - 8 * (g_mc + g_mh));
    SetDlgItemText(g_hDlg, IDC_SUM, buf);

    SendDlgItemMessage(g_hDlg, IDC_LAYOUT, LM_SETPARAMS, g_mc,
                       MAKELPARAM(g_mh, 0));
    update_analysis();
    update_output_name();
}

static void set_params(int mc, int mh)
{
    g_mc = mc;
    g_mh = mh;
    CheckDlgButton(g_hDlg, IDC_MAXTAU, mc + mh == 16);
    update_params();
}

/* max_count / max_hash from an extension of the form .Exy, as written by
 * the encrypt mode (x, y in hex).  Name only, no disk access. */
static BOOL ext_params(char *path, int *pmc, int *pmh)
{
    char *ext = find_ext(path);
    int mc, mh;

    if (ext == NULL || lstrlen(ext) != 3 || (ext[0] != 'E' && ext[0] != 'e'))
        return FALSE;
    mc = hexval(ext[1]);
    mh = hexval(ext[2]);
    if (mc < 1 || mh < 1 || mc + mh > 16)
        return FALSE;
    *pmc = mc;
    *pmh = mh;
    return TRUE;
}

/* In decrypt mode, set sigma/tau from the input name.  Cheap enough to
 * run on every keystroke.  Returns TRUE if the parameters changed. */
static BOOL detect_params(void)
{
    char in[PATHLEN], buf[80];
    int mc, mh;

    if (g_encrypt || !get_path(IDC_INPUT, in) || !ext_params(in, &mc, &mh) ||
        (mc == g_mc && mh == g_mh))
        return FALSE;
    wsprintf(buf, "sigma %d, tau %d taken from the file name.",
             8 * mc, 8 * mh);
    set_info(buf);
    set_params(mc, mh);
    return TRUE;
}

/* Re-read the input file size and refresh everything shown. */
static void refresh_size(void)
{
    char in[PATHLEN];
    HFILE hf;

    g_inSize = -1;
    if (get_path(IDC_INPUT, in))
    {
        hf = _lopen(in, READ);
        if (hf != HFILE_ERROR)
        {
            g_inSize = _llseek(hf, 0L, 2);
            _lclose(hf);
        }
    }
    update_params();
}

static void refresh_input(void)
{
    detect_params();
    refresh_size();
}

static void set_mode(BOOL encrypt)
{
    g_encrypt = encrypt;
    CheckRadioButton(g_hDlg, IDC_ENC, IDC_DEC, encrypt ? IDC_ENC : IDC_DEC);
    EnableWindow(GetDlgItem(g_hDlg, IDC_VERIFY), encrypt && !g_busy);
    SetDlgItemText(g_hDlg, IDC_START, encrypt ? "Encrypt" : "Decrypt");
    refresh_input();
}

static void on_hscroll(HWND hCtl, int code, int pos)
{
    int id = GetDlgCtrlID(hCtl);
    int v = (id == IDC_SIGMA) ? g_mc : g_mh;

    switch (code)
    {
    case SB_LINELEFT:      v -= 1; break;
    case SB_LINERIGHT:     v += 1; break;
    case SB_PAGELEFT:      v -= 4; break;
    case SB_PAGERIGHT:     v += 4; break;
    case SB_LEFT:          v = 1;  break;
    case SB_RIGHT:         v = 15; break;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION: v = pos; break;
    default:               return;
    }
    if (v < 1)
        v = 1;
    if (v > 15)
        v = 15;

    if (id == IDC_SIGMA)
    {
        g_mc = v;
        if (g_mc + g_mh > 16)
            g_mh = 16 - g_mc;
    }
    else
    {
        /* The tau bar stays enabled (a disabled scroll bar loses its
         * thumb in Windows 3.1); moving it turns off "Maximize". */
        CheckDlgButton(g_hDlg, IDC_MAXTAU, FALSE);
        g_mh = v;
        if (g_mc + g_mh > 16)
            g_mc = 16 - g_mh;
    }
    update_params();
}

/* ---- File dialogs ------------------------------------------------------------ */

static void browse(int id)
{
    OPENFILENAME ofn;
    char file[PATHLEN];
    BOOL save = (id == IDC_OUTPUT);
    BOOL ok;

    GetDlgItemText(g_hDlg, id, file, PATHLEN);
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hDlg;
    ofn.lpstrFilter = "All Files (*.*)\0*.*\0"
                      "SCB Encrypted (*.E*)\0*.E*\0";
    ofn.nFilterIndex = (id == IDC_INPUT && !g_encrypt) ? 2 : 1;
    ofn.lpstrFile = file;
    ofn.nMaxFile = PATHLEN;
    ofn.lpstrTitle = id == IDC_INPUT ? "Select Input File" :
                     id == IDC_KEY ? "Select Key File (first 16 bytes)" :
                                     "Save Output As";
    ofn.Flags = OFN_HIDEREADONLY | OFN_PATHMUSTEXIST |
                (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);

    ok = save ? GetSaveFileName(&ofn) : GetOpenFileName(&ofn);
    if (!ok)
        return;
    AnsiUpper(file);
    if (id == IDC_OUTPUT)
    {
        g_settingOut = TRUE;
        SetDlgItemText(g_hDlg, IDC_OUTPUT, file);
        g_settingOut = FALSE;
        g_outAuto = FALSE;
        g_outAsked = TRUE;      /* OFN_OVERWRITEPROMPT has asked */
    }
    else
    {
        SetDlgItemText(g_hDlg, id, file);
        if (id == IDC_INPUT)
            refresh_input();
    }
}

/* ---- The actual work ---------------------------------------------------------- */

static void set_busy(BOOL busy)
{
    static const int ids[] = {
        IDC_ENC, IDC_DEC, IDC_INPUT, IDC_KEY, IDC_OUTPUT, IDC_BR_INPUT,
        IDC_BR_KEY, IDC_BR_OUTPUT, IDC_NEWKEY, IDC_SIGMA, IDC_TAU,
        IDC_MAXTAU, IDC_START, 0
    };
    int i;
    HMENU hMenu = GetMenu(g_hDlg);

    g_busy = busy;
    for (i = 0; ids[i] != 0; ++i)
        EnableWindow(GetDlgItem(g_hDlg, ids[i]), !busy);
    EnableWindow(GetDlgItem(g_hDlg, IDC_VERIFY), !busy && g_encrypt);
    EnableWindow(GetDlgItem(g_hDlg, IDC_STOP), busy);
    EnableMenuItem(hMenu, 0, MF_BYPOSITION | (busy ? MF_GRAYED : MF_ENABLED));
    EnableMenuItem(hMenu, 1, MF_BYPOSITION | (busy ? MF_GRAYED : MF_ENABLED));
    DrawMenuBar(g_hDlg);
    if (busy)
        SetFocus(GetDlgItem(g_hDlg, IDC_STOP));
    else
        SetFocus(GetDlgItem(g_hDlg, IDC_START));
}

/* Read a whole file into huge memory, with progress. */
static int read_whole(LPCSTR path, u8 SCB_HUGE **pbuf, u32 *plen,
                      u32 base, u32 span)
{
    HFILE hf = _lopen(path, READ);
    long size;
    u32 done = 0;
    UINT n;
    u8 SCB_HUGE *buf;

    *pbuf = NULL;
    if (hf == HFILE_ERROR)
        return -1;
    size = _llseek(hf, 0L, 2);
    _llseek(hf, 0L, 0);
    if (size < 0)
    {
        _lclose(hf);
        return -1;
    }
    buf = (u8 SCB_HUGE *)scb_halloc((u32)size);
    if (buf == NULL)
    {
        _lclose(hf);
        return -2;
    }
    stage(base, span);
    while (done < (u32)size)
    {
        /* chunks start at multiples of 32 KB: never straddle 64 KB */
        n = (UINT)(((u32)size - done) < IOCHUNK ? ((u32)size - done) : IOCHUNK);
        if (_lread(hf, (void SCB_HUGE *)(buf + done), n) != n)
        {
            _lclose(hf);
            scb_hfree(buf);
            return -1;
        }
        done += n;
        if (progress_cb(NULL, done, (u32)size))
        {
            _lclose(hf);
            scb_hfree(buf);
            return -3;
        }
    }
    _lclose(hf);
    *pbuf = buf;
    *plen = (u32)size;
    return 0;
}

static int write_whole(LPCSTR path, const u8 SCB_HUGE *buf, u32 len,
                       u32 base, u32 span)
{
    HFILE hf = _lcreat(path, 0);
    u32 done = 0;
    UINT n;
    OFSTRUCT of;

    if (hf == HFILE_ERROR)
        return -1;
    stage(base, span);
    while (done < len)
    {
        n = (UINT)((len - done) < IOCHUNK ? (len - done) : IOCHUNK);
        if (_lwrite(hf, (const void SCB_HUGE *)(buf + done), n) != n)
        {
            _lclose(hf);
            OpenFile(path, &of, OF_DELETE);     /* disk full: no stub */
            return -1;
        }
        done += n;
        progress_cb(NULL, done, len);
    }
    _lclose(hf);
    return 0;
}

static void fail(LPCSTR msg)
{
    if (g_cancel)
    {
        set_badge(BADGE_IDLE, "Cancelled");
        set_info("No file was written.");
        return;
    }
    set_badge(BADGE_ERR, "Error");
    set_info(msg);
    MessageBeep(MB_ICONEXCLAMATION);
}

static void run_job(void)
{
    char in[PATHLEN], keyp[PATHLEN], out[PATHLEN];
    char buf[160], n1[16], sz[48];
    u8 key[16];
    u8 SCB_HUGE *kbuf = NULL;
    u8 SCB_HUGE *src = NULL;
    u8 SCB_HUGE *dst = NULL;
    u8 SCB_HUGE *chk = NULL;
    u32 klen, len, errors = 0;
    BOOL verify = g_encrypt && IsDlgButtonChecked(g_hDlg, IDC_VERIFY);
    BOOL secure;
    DWORD t0, ms;
    scb_stats st, st2;
    int ret, e, fmc, fmh, mc = g_mc, mh = g_mh;
    u32 split = verify ? 500 : 900;

    if (!get_path(IDC_INPUT, in))
    {
        fail("Please select an input file.");
        return;
    }
    if (!get_path(IDC_KEY, keyp))
    {
        fail("Please select a key file.");
        return;
    }
    if (!get_path(IDC_OUTPUT, out))
    {
        fail("Please choose an output file.");
        return;
    }
    refresh_size();             /* the file may have changed meanwhile */
    AnsiUpper(in);
    AnsiUpper(out);
    if (lstrcmp(in, out) == 0)
    {
        fail("Output file must differ from the input file.");
        return;
    }

    /* refresh_size() above has just re-read the input size: warn before
     * anything is read or allocated.  Lines are kept short so the box is
     * no wider than the main window (fits 640 x 480). */
    if (g_encrypt && g_inSize >= 16 && !is_secure((u32)g_inSize, mc))
    {
        fmt_pow2(sz, 8 * mc);
        wsprintf(buf, "%s is too large for sigma %d:\nSCB is secure only "
                 "for files up to %s.\n\nEncrypt anyway?",
                 (LPSTR)base_name(in), 8 * mc, (LPSTR)sz);
        if (MessageBox(g_hDlg, buf, "SCB",
                       MB_YESNO | MB_ICONEXCLAMATION | MB_DEFBUTTON2) != IDYES)
            return;
    }
    if (g_encrypt && g_inSize >= 16)
    {
        e = risk_exp(log2ceil(((u32)g_inSize + 15) / 16), mh);
        if (risk_level(e) == RATE_BAD)
        {
            if (e >= 0)
                lstrcpy(sz, "errors are likely.");
            else
            {
                lstrcpy(sz, "the error risk is about ");
                fmt_risk(sz + 24, e);
                lstrcat(sz, ".");
            }
            wsprintf(buf, "With tau %d, %s may not decrypt\ncorrectly: %s"
                     "\n\nEncrypt anyway?", 8 * mh, (LPSTR)base_name(in),
                     (LPSTR)sz);
            if (MessageBox(g_hDlg, buf, "SCB",
                           MB_YESNO | MB_ICONEXCLAMATION | MB_DEFBUTTON2) !=
                IDYES)
                return;
        }
    }
    /* decrypting with other values than the file was made with gives a
     * wrong result, without any error */
    if (!g_encrypt && ext_params(in, &fmc, &fmh) && (fmc != mc || fmh != mh))
    {
        wsprintf(buf, "The name %s says sigma %d, tau %d,\nbut sigma %d, "
                 "tau %d are set: decrypting\nwith them gives a wrong "
                 "result.\n\nDecrypt anyway?", (LPSTR)base_name(in),
                 8 * fmc, 8 * fmh, 8 * mc, 8 * mh);
        if (MessageBox(g_hDlg, buf, "SCB",
                       MB_YESNO | MB_ICONEXCLAMATION | MB_DEFBUTTON2) != IDYES)
            return;
    }

    /* Any existing output file, suggested or typed, unless the Save
     * dialog has just asked about it (that answer counts once). */
    if (file_exists(out) && !g_outAsked)
    {
        wsprintf(buf, "%s already exists.\n\nReplace it?",
                 (LPSTR)base_name(out));
        if (MessageBox(g_hDlg, buf, "SCB", MB_YESNO | MB_ICONQUESTION) != IDYES)
            return;
    }
    g_outAsked = FALSE;

    set_busy(TRUE);
    g_cancel = FALSE;
    t0 = GetTickCount();
    set_badge(BADGE_BUSY, "Reading...");

    /* key: first 16 bytes of the key file */
    ret = read_whole(keyp, &kbuf, &klen, 0, 0);
    if (ret != 0 || klen < 16)
    {
        fail(ret != 0 ? "Cannot read key file." :
                        "Key file must contain at least 16 bytes.");
        goto done;
    }
    memcpy(key, (u8 *)kbuf, 16);
    scb_hfree(kbuf);
    kbuf = NULL;

    ret = read_whole(in, &src, &len, 0, 50);
    if (ret != 0)
    {
        fail(ret == -2 ? "Not enough memory for the input file." :
             ret == -3 ? "Cancelled." : "Cannot read input file.");
        goto done;
    }
    if (len < 16)
    {
        fail("Input file must contain at least 16 bytes.");
        goto done;
    }
    dst = (u8 SCB_HUGE *)scb_halloc(len);
    if (dst == NULL)
    {
        fail("Not enough memory.");
        goto done;
    }

    fmt_num(n1, len);
    wsprintf(buf, "%s (%s bytes), sigma %d, tau %d", (LPSTR)base_name(in),
             (LPSTR)n1, 8 * mc, 8 * mh);
    set_info(buf);
    set_badge(BADGE_BUSY, g_encrypt ? "Encrypting..." : "Decrypting...");
    stage(50, split - 50);
    if (g_encrypt)
        ret = scb_encrypt(key, src, dst, len, mc, mh, &st, progress_cb, NULL);
    else
        ret = scb_decrypt(key, src, dst, len, mc, mh, &st, progress_cb, NULL);

    if (ret == SCB_OK && verify)
    {
        chk = (u8 SCB_HUGE *)scb_halloc(len);
        if (chk == NULL)
        {
            fail("Not enough memory to verify.");
            goto done;
        }
        set_badge(BADGE_BUSY, "Verifying...");
        stage(split, 900 - split);
        ret = scb_decrypt(key, dst, chk, len, mc, mh, &st2, progress_cb,
                          NULL);
        if (ret == SCB_OK)
            errors = scb_block_diff(src, chk, len);
    }
    if (ret != SCB_OK)
    {
        fail(ret == SCB_ERR_CANCEL ? "Cancelled - no file written." :
             ret == SCB_ERR_NOMEM ? "Not enough memory for the hash table." :
                                    "SCB failed.");
        goto done;
    }

    set_badge(BADGE_BUSY, "Writing...");
    if (write_whole(out, dst, len, 900, 100) != 0)
    {
        fail("Failed to write output file.");
        goto done;
    }
    set_progress(1000);
    ms = GetTickCount() - t0;

    secure = is_secure(len, mc);
    fmt_num(n1, st.blocks);
    wsprintf(buf, "%s blocks in %lu.%02lu s.\nWrote %s", (LPSTR)n1,
             ms / 1000, (ms % 1000) / 10, (LPSTR)base_name(out));
    set_info(buf);
    show_repeats(&st);

    if (g_encrypt && verify)
    {
        if (errors == 0)
            set_badge(secure ? BADGE_OK : BADGE_WARN,
                      secure ? "Encrypted - error-free" :
                               "Error-free, but INSECURE");
        else
        {
            wsprintf(buf, "%lu block error%s on decryption!", errors,
                     errors == 1 ? (LPSTR)"" : (LPSTR)"s");
            set_badge(BADGE_WARN, buf);
        }
    }
    else if (g_encrypt)
        set_badge(secure ? BADGE_OK : BADGE_WARN,
                  secure ? "Encrypted (not verified)" :
                           "Encrypted, but INSECURE");
    else
        set_badge(BADGE_OK, "Decrypted");

done:
    scb_hfree(kbuf);
    scb_hfree(src);
    scb_hfree(dst);
    scb_hfree(chk);
    memset(key, 0, sizeof(key));
    set_busy(FALSE);
    if (g_cancel)
        set_progress(0);
    g_cancel = FALSE;
    if (g_exitAfter)
        DestroyWindow(g_hDlg);
}

/* ---- Custom controls ------------------------------------------------------------ */

static void draw_sunken(HDC hdc, const RECT *r)
{
    HPEN hShadow = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNSHADOW));
    HPEN hLight = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNHIGHLIGHT));
    HPEN hOld = SelectObject(hdc, hShadow);

    MoveTo(hdc, r->left, r->bottom - 1);
    LineTo(hdc, r->left, r->top);
    LineTo(hdc, r->right, r->top);
    SelectObject(hdc, hLight);
    MoveTo(hdc, r->right - 1, r->top + 1);
    LineTo(hdc, r->right - 1, r->bottom - 1);
    LineTo(hdc, r->left, r->bottom - 1);
    SelectObject(hdc, hOld);
    DeleteObject(hShadow);
    DeleteObject(hLight);
}

static HFONT select_dlg_font(HWND hwnd, HDC hdc)
{
    HFONT hf = (HFONT)SendMessage(GetParent(hwnd), WM_GETFONT, 0, 0);
    return hf ? SelectObject(hdc, hf) : NULL;
}

LRESULT CALLBACK _export ProgressWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                         LPARAM lParam)
{
    PAINTSTRUCT ps;
    RECT rc, part;
    HDC hdc;
    HFONT hOld;
    char txt[8];
    int pos, split, len, x, y;
    DWORD ext;

    switch (msg)
    {
    case PM_SETPOS:
        SetWindowWord(hwnd, 0, (WORD)wParam);
        InvalidateRect(hwnd, NULL, FALSE);
        UpdateWindow(hwnd);
        return 0;

    case WM_PAINT:
        hdc = BeginPaint(hwnd, &ps);
        hOld = select_dlg_font(hwnd, hdc);
        GetClientRect(hwnd, &rc);
        draw_sunken(hdc, &rc);
        InflateRect(&rc, -1, -1);
        pos = (int)GetWindowWord(hwnd, 0);
        split = rc.left + (int)((long)(rc.right - rc.left) * pos / 1000);
        wsprintf(txt, "%d%%", pos / 10);
        len = lstrlen(txt);
        ext = GetTextExtent(hdc, txt, len);
        x = (rc.left + rc.right - (int)LOWORD(ext)) / 2;
        y = (rc.top + rc.bottom - (int)HIWORD(ext)) / 2;

        /* left part: white on blue; right part: black on white */
        part = rc;
        part.right = split;
        SetBkColor(hdc, RGB(0, 0, 128));
        SetTextColor(hdc, RGB(255, 255, 255));
        ExtTextOut(hdc, x, y, ETO_OPAQUE | ETO_CLIPPED, &part, txt, len,
                   NULL);
        part = rc;
        part.left = split;
        SetBkColor(hdc, RGB(255, 255, 255));
        SetTextColor(hdc, RGB(0, 0, 0));
        ExtTextOut(hdc, x, y, ETO_OPAQUE | ETO_CLIPPED, &part, txt, len,
                   NULL);
        if (hOld)
            SelectObject(hdc, hOld);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK _export BadgeWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                      LPARAM lParam)
{
    static const COLORREF bg[] = {
        0, RGB(0, 0, 128), RGB(0, 128, 0), RGB(255, 255, 0), RGB(128, 0, 0)
    };
    static const COLORREF fg[] = {
        RGB(0, 0, 0), RGB(255, 255, 255), RGB(255, 255, 255), RGB(0, 0, 0),
        RGB(255, 255, 255)
    };
    PAINTSTRUCT ps;
    RECT rc;
    HDC hdc;
    HFONT hOld;
    HBRUSH hbr;
    char txt[80];
    int state;

    switch (msg)
    {
    case BM_SETSTATE_:
        SetWindowWord(hwnd, 0, (WORD)wParam);
        return 0;

    case WM_SETTEXT:
        DefWindowProc(hwnd, msg, wParam, lParam);
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        hdc = BeginPaint(hwnd, &ps);
        hOld = select_dlg_font(hwnd, hdc);
        state = (int)GetWindowWord(hwnd, 0);
        GetClientRect(hwnd, &rc);
        draw_sunken(hdc, &rc);
        InflateRect(&rc, -1, -1);
        hbr = CreateSolidBrush(state == BADGE_IDLE ?
                               GetSysColor(COLOR_BTNFACE) : bg[state]);
        FillRect(hdc, &rc, hbr);
        DeleteObject(hbr);
        GetWindowText(hwnd, txt, sizeof(txt));
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, fg[state]);
        DrawText(hdc, txt, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (hOld)
            SelectObject(hdc, hOld);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* A one-line label like LTEXT, except that the text between two \1
 * characters is drawn in the colour of the rating set with RM_SETLEVEL. */
LRESULT CALLBACK _export RatedWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                      LPARAM lParam)
{
    static const COLORREF color[] = {
        0, RGB(0, 128, 0), RGB(128, 128, 0), RGB(128, 0, 0)
    };
    PAINTSTRUCT ps;
    RECT rc;
    HDC hdc;
    HFONT hOld;
    HBRUSH hbr;
    char txt[96];
    char *p, *end;
    int x, level;
    BOOL rated = FALSE;

    switch (msg)
    {
    case RM_SETLEVEL:
        SetWindowWord(hwnd, 0, (WORD)wParam);
        return 0;

    case WM_SETTEXT:
        DefWindowProc(hwnd, msg, wParam, lParam);
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        hdc = BeginPaint(hwnd, &ps);
        hOld = select_dlg_font(hwnd, hdc);
        level = (int)GetWindowWord(hwnd, 0);
        GetClientRect(hwnd, &rc);
        hbr = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
        FillRect(hdc, &rc, hbr);
        DeleteObject(hbr);
        SetBkMode(hdc, TRANSPARENT);
        GetWindowText(hwnd, txt, sizeof(txt));

        /* draw the pieces between the \1 marks, toggling the colour */
        x = 0;
        for (p = txt; *p != '\0'; p = (*end != '\0') ? end + 1 : end)
        {
            for (end = p; *end != '\0' && *end != '\1'; ++end)
                ;
            SetTextColor(hdc, (rated && level != RATE_NONE) ?
                         color[level] : GetSysColor(COLOR_BTNTEXT));
            TextOut(hdc, x, 0, p, (int)(end - p));
            x += (int)LOWORD(GetTextExtent(hdc, p, (int)(end - p)));
            if (*end == '\1')
                rated = !rated;
        }
        if (hOld)
            SelectObject(hdc, hOld);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* The 128-bit block a repeated plaintext block is turned into before
 * encryption: [ zero bytes | counter (sigma) | truncated hash (tau) ]. */
LRESULT CALLBACK _export LayoutWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                       LPARAM lParam)
{
    PAINTSTRUCT ps;
    RECT rc, cell;
    HDC hdc;
    HFONT hOld;
    HBRUSH hbr;
    int mc, mh, i, w, zero;
    COLORREF bk, fg;
    char *label;

    switch (msg)
    {
    case LM_SETPARAMS:
        SetWindowWord(hwnd, 0, (WORD)wParam);
        SetWindowWord(hwnd, 2, LOWORD(lParam));
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_PAINT:
        hdc = BeginPaint(hwnd, &ps);
        hOld = select_dlg_font(hwnd, hdc);
        mc = (int)GetWindowWord(hwnd, 0);
        mh = (int)GetWindowWord(hwnd, 2);
        zero = 16 - mc - mh;
        GetClientRect(hwnd, &rc);
        w = (rc.right - rc.left) / 16;
        SetBkMode(hdc, TRANSPARENT);
        hbr = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
        FillRect(hdc, &rc, hbr);
        DeleteObject(hbr);
        for (i = 0; i < 16; ++i)
        {
            if (i < zero)
            {
                bk = RGB(192, 192, 192); fg = RGB(0, 0, 0); label = "0";
            }
            else if (i < zero + mc)
            {
                bk = RGB(255, 255, 0); fg = RGB(0, 0, 0); label = "C";
            }
            else
            {
                bk = RGB(0, 128, 128); fg = RGB(255, 255, 255); label = "H";
            }
            SetRect(&cell, rc.left + i * w, rc.top, rc.left + (i + 1) * w + 1,
                    rc.bottom);
            hbr = CreateSolidBrush(bk);
            SelectObject(hdc, hbr);
            SelectObject(hdc, GetStockObject(BLACK_PEN));
            Rectangle(hdc, cell.left, cell.top, cell.right, cell.bottom);
            SelectObject(hdc, GetStockObject(WHITE_BRUSH));
            DeleteObject(hbr);
            SetTextColor(hdc, fg);
            DrawText(hdc, label, 1, &cell,
                     DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        if (hOld)
            SelectObject(hdc, hOld);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* ---- Dialog procedures ------------------------------------------------------------ */

static void center_window(HWND hwnd, HWND hOwner);

/* Fill in what the standard Windows 3.1 About boxes show: the mode,
 * free memory and free system resources, read when the box opens. */
static void about_init(HWND hDlg)
{
    char buf[40], num[16];

    /* (C) -> the real copyright sign (0xA9 in the Windows character set),
     * written as an escape so the source files stay plain ASCII. */
    SetDlgItemText(hDlg, IDC_ABOUT_COPY, "Copyright \251 2026 Fabio Banfi");

    SetDlgItemText(hDlg, IDC_ABOUT_MODE, (GetWinFlags() & WF_ENHANCED) ?
                   "386 Enhanced Mode" : "Standard Mode");

    fmt_num(num, GetFreeSpace(0) / 1024);
    wsprintf(buf, "%s KB Free", (LPSTR)num);
    SetDlgItemText(hDlg, IDC_ABOUT_MEM, buf);

    wsprintf(buf, "%u%% Free",
             GetFreeSystemResources(GFSR_SYSTEMRESOURCES));
    SetDlgItemText(hDlg, IDC_ABOUT_RES, buf);

    center_window(hDlg, GetParent(hDlg));
}

BOOL CALLBACK _export AboutDlgProc(HWND hDlg, UINT msg, WPARAM wParam,
                                   LPARAM lParam)
{
    (void)lParam;
    switch (msg)
    {
    case WM_INITDIALOG:
        about_init(hDlg);
        return TRUE;
    case WM_COMMAND:
        if (wParam == IDOK || wParam == IDCANCEL)
        {
            EndDialog(hDlg, 0);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

static void about_box(void)
{
    FARPROC proc = MakeProcInstance((FARPROC)AboutDlgProc, g_hInst);
    /* Plain Windows look, like the system About boxes: white background,
     * standard frame, no CTL3D.  Switch CTL3D's automatic 3-D look off
     * while the box is open. */
    BOOL plain = g_hCtl3d != NULL && pCtl3dUnAutoSubclass != NULL;

    if (plain)
        pCtl3dUnAutoSubclass();
    DialogBox(g_hInst, "ABOUTDLG", g_hDlg, (DLGPROC)proc);
    if (plain)
        pCtl3dAutoSubclass(g_hInst);
    FreeProcInstance(proc);
}

/* Center hwnd on hOwner (or on the screen if NULL), kept on screen. */
static void center_window(HWND hwnd, HWND hOwner)
{
    RECT rw, ro;
    int cx = GetSystemMetrics(SM_CXSCREEN);
    int cy = GetSystemMetrics(SM_CYSCREEN);
    int x, y;

    GetWindowRect(hwnd, &rw);
    if (hOwner != NULL)
        GetWindowRect(hOwner, &ro);
    else
        SetRect(&ro, 0, 0, cx, cy);
    x = (ro.left + ro.right - (rw.right - rw.left)) / 2;
    y = (ro.top + ro.bottom - (rw.bottom - rw.top)) / 2;
    if (x + (rw.right - rw.left) > cx)
        x = cx - (rw.right - rw.left);
    if (y + (rw.bottom - rw.top) > cy)
        y = cy - (rw.bottom - rw.top);
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    SetWindowPos(hwnd, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

/* ---- Random key file ------------------------------------------------------------- *
 * Windows 3.1 has no cryptographic random source, so - like PGP did - the
 * user moves the mouse and every position is mixed, together with
 * millisecond timer readings, into a 128-bit pool with SHA-256:
 *     pool = SHA-256(pool XOR sample)[0..15]
 * After ENTROPY_SAMPLES distinct mouse positions the key is
 * SHA-256(pool XOR 0x5C..)[0..15]. */

#define ENTROPY_SAMPLES 256

static u8   g_pool[16];
static int  g_samples;
static char g_keyPath[PATHLEN];

static u32 ms_timer(void)
{
    TIMERINFO ti;
    ti.dwSize = sizeof(ti);
    return TimerCount(&ti) ? ti.dwmsSinceStart : GetTickCount();
}

static void pool_mix(u16 a, u16 b, u32 c, u32 d)
{
    static u16 n;
    u8 x[16], h[32];
    int i;

    x[0] = (u8)a; x[1] = (u8)(a >> 8);
    x[2] = (u8)b; x[3] = (u8)(b >> 8);
    for (i = 0; i < 4; ++i)
    {
        x[4 + i] = (u8)(c >> (8 * i));
        x[8 + i] = (u8)(d >> (8 * i));
    }
    x[12] = (u8)n; x[13] = (u8)(n >> 8);
    x[14] = (u8)g_samples; x[15] = (u8)(g_samples >> 8);
    ++n;
    for (i = 0; i < 16; ++i)
        x[i] ^= g_pool[i];
    sha256_16(x, h);
    memcpy(g_pool, h, 16);
    memset(h, 0, sizeof(h));
}

/* The scribble area: collects mouse movement, draws coloured dots. */
LRESULT CALLBACK _export EntropyWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                        LPARAM lParam)
{
    static const COLORREF dot[8] = {
        RGB(0, 0, 128), RGB(0, 128, 0), RGB(0, 128, 128), RGB(128, 0, 0),
        RGB(128, 0, 128), RGB(128, 128, 0), RGB(0, 0, 255), RGB(255, 0, 0)
    };
    static DWORD last;
    HDC hdc;
    HBRUSH hbr;
    RECT rc;
    int x, y;

    if (msg == WM_MOUSEMOVE)
    {
        if ((DWORD)lParam == last)
            return 0;
        last = (DWORD)lParam;
        x = (int)LOWORD(lParam);
        y = (int)HIWORD(lParam);
        pool_mix((u16)x, (u16)y, ms_timer(), (u32)GetMessageTime());
        if (g_samples < ENTROPY_SAMPLES)
            ++g_samples;
        hdc = GetDC(hwnd);
        hbr = CreateSolidBrush(dot[g_pool[0] & 7]);
        SetRect(&rc, x - 1, y - 1, x + 2, y + 2);
        FillRect(hdc, &rc, hbr);
        DeleteObject(hbr);
        ReleaseDC(hwnd, hdc);
        SendMessage(GetParent(hwnd), WM_COMMAND, GetDlgCtrlID(hwnd),
                    MAKELPARAM(hwnd, 0));
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

static BOOL save_key(HWND hDlg, const u8 *key)
{
    OPENFILENAME ofn;
    HFILE hf;
    UINT n;

    lstrcpy(g_keyPath, "SCB.KEY");
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hDlg;
    ofn.lpstrFilter = "Key Files (*.KEY)\0*.KEY\0All Files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = g_keyPath;
    ofn.nMaxFile = PATHLEN;
    ofn.lpstrDefExt = "KEY";
    ofn.lpstrTitle = "Save New Key File";
    ofn.Flags = OFN_HIDEREADONLY | OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT;
    if (!GetSaveFileName(&ofn))
        return FALSE;
    AnsiUpper(g_keyPath);

    hf = _lcreat(g_keyPath, 0);
    n = (hf == HFILE_ERROR) ? 0 : _lwrite(hf, (const void SCB_HUGE *)key, 16);
    if (hf != HFILE_ERROR)
        _lclose(hf);
    if (n != 16)
    {
        MessageBox(hDlg, "Cannot write the key file.", "SCB",
                   MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }
    return TRUE;
}

BOOL CALLBACK _export KeyDlgProc(HWND hDlg, UINT msg, WPARAM wParam,
                                 LPARAM lParam)
{
    POINT pt;
    u8 x[16], h[32];
    int i;

    switch (msg)
    {
    case WM_INITDIALOG:
        center_window(hDlg, GetParent(hDlg));
        g_samples = 0;
        GetCursorPos(&pt);
        pool_mix((u16)pt.x, (u16)GetCurrentTask(), ms_timer(),
                 GetFreeSpace(0) ^ GetCurrentTime());
        EnableWindow(GetDlgItem(hDlg, IDOK), FALSE);
        return TRUE;

    case WM_COMMAND:
        switch (wParam)
        {
        case IDC_ENTROPY:
            SendDlgItemMessage(hDlg, IDC_KPROGRESS, PM_SETPOS,
                               (WPARAM)((long)g_samples * 1000 /
                                        ENTROPY_SAMPLES), 0);
            if (g_samples == ENTROPY_SAMPLES &&
                !IsWindowEnabled(GetDlgItem(hDlg, IDOK)))
            {
                EnableWindow(GetDlgItem(hDlg, IDOK), TRUE);
                SetDlgItemText(hDlg, IDC_KTEXT,
                               "Enough randomness collected. Save the key, "
                               "and keep it safe: without it your files "
                               "cannot be decrypted.");
            }
            return TRUE;
        case IDOK:
            for (i = 0; i < 16; ++i)
                x[i] = (u8)(g_pool[i] ^ 0x5C);
            sha256_16(x, h);
            if (save_key(hDlg, h))
                EndDialog(hDlg, 1);
            memset(x, 0, sizeof(x));
            memset(h, 0, sizeof(h));
            return TRUE;
        case IDCANCEL:
            EndDialog(hDlg, 0);
            return TRUE;
        }
        break;

    case WM_DESTROY:
        memset(g_pool, 0, sizeof(g_pool));
        break;
    }
    (void)lParam;
    return FALSE;
}

static void new_key(void)
{
    FARPROC proc = MakeProcInstance((FARPROC)KeyDlgProc, g_hInst);
    int ok = DialogBox(g_hInst, "KEYDLG", g_hDlg, (DLGPROC)proc);
    char buf[PATHLEN + 32];

    FreeProcInstance(proc);
    if (ok == 1)
    {
        SetDlgItemText(g_hDlg, IDC_KEY, g_keyPath);
        set_badge(BADGE_OK, "New key saved");
        wsprintf(buf, "Key file %s (16 bytes).", (LPSTR)base_name(g_keyPath));
        set_info(buf);
    }
}

static void init_dialog(HWND hDlg)
{
    HDC hdc;
    int h;

    g_hDlg = hDlg;
    if (g_hCtl3d != NULL)
        pCtl3dSubclassDlgEx(hDlg, 0xFFFF);

    /* sigma and tau in the Symbol font ('s' and 't') */
    hdc = GetDC(hDlg);
    h = -MulDiv(14, GetDeviceCaps(hdc, LOGPIXELSY), 72);
    ReleaseDC(hDlg, hdc);
    g_hSymFont = CreateFont(h, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                            SYMBOL_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                            DEFAULT_PITCH | FF_DONTCARE, "Symbol");
    SendDlgItemMessage(hDlg, IDC_SIGMA_SYM, WM_SETFONT,
                       (WPARAM)g_hSymFont, FALSE);
    SendDlgItemMessage(hDlg, IDC_TAU_SYM, WM_SETFONT,
                       (WPARAM)g_hSymFont, FALSE);

    SetScrollRange(GetDlgItem(hDlg, IDC_SIGMA), SB_CTL, 1, 15, FALSE);
    SetScrollRange(GetDlgItem(hDlg, IDC_TAU), SB_CTL, 1, 15, FALSE);
    SendDlgItemMessage(hDlg, IDC_INPUT, EM_LIMITTEXT, PATHLEN - 9, 0);
    SendDlgItemMessage(hDlg, IDC_KEY, EM_LIMITTEXT, PATHLEN - 1, 0);
    SendDlgItemMessage(hDlg, IDC_OUTPUT, EM_LIMITTEXT, PATHLEN - 1, 0);

    CheckDlgButton(hDlg, IDC_VERIFY, TRUE);
    CheckDlgButton(hDlg, IDC_MAXTAU, TRUE);
    set_mode(TRUE);
    set_badge(BADGE_IDLE, "Ready");
    set_info("Choose an input file and a key file.");
}

BOOL CALLBACK _export MainDlgProc(HWND hDlg, UINT msg, WPARAM wParam,
                                  LPARAM lParam)
{
    int id, code;

    switch (msg)
    {
    case WM_INITDIALOG:
        init_dialog(hDlg);
        return TRUE;

    case WM_CTLCOLOR:
        /* Without CTL3D, make the dialog grey like a CTL3D one. */
        if (g_hCtl3d == NULL &&
            (HIWORD(lParam) == CTLCOLOR_DLG ||
             HIWORD(lParam) == CTLCOLOR_STATIC ||
             HIWORD(lParam) == CTLCOLOR_BTN))
        {
            SetBkColor((HDC)wParam, GetSysColor(COLOR_BTNFACE));
            return (BOOL)g_hbrFace;
        }
        return FALSE;

    case WM_SYSCOLORCHANGE:
        if (g_hCtl3d != NULL && pCtl3dColorChange != NULL)
            pCtl3dColorChange();
        if (g_hbrFace)
            DeleteObject(g_hbrFace);
        g_hbrFace = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
        return FALSE;

    case WM_HSCROLL:
        if (!g_busy)
            on_hscroll((HWND)HIWORD(lParam), (int)wParam, (int)LOWORD(lParam));
        return TRUE;

    case WM_COMMAND:
        id = (int)wParam;
        code = (int)HIWORD(lParam);
        if (g_busy && id != IDC_STOP && id != IDCANCEL && id != IDC_EXIT &&
            id != IDM_EXIT && id != IDM_ABOUT)
            return TRUE;
        switch (id)
        {
        case IDC_ENC:
        case IDC_DEC:
            if (code == BN_CLICKED)
            {
                /* a name chosen for the other operation doesn't carry
                 * over: suggest one again */
                if ((id == IDC_ENC) != g_encrypt)
                    g_outAuto = TRUE;
                set_mode(id == IDC_ENC);
            }
            return TRUE;
        case IDC_MAXTAU:
            if (code == BN_CLICKED)
                update_params();
            return TRUE;
        case IDC_INPUT:
            if (code == EN_CHANGE)
            {
                g_outAuto = TRUE;   /* new input: suggest an output name */
                if (!detect_params())
                    update_output_name();
            }
            else if (code == EN_KILLFOCUS)
                refresh_size();
            return TRUE;
        case IDC_OUTPUT:
            if (code == EN_CHANGE && !g_settingOut)
            {
                g_outAuto =
                    GetWindowTextLength(GetDlgItem(hDlg, IDC_OUTPUT)) == 0;
                g_outAsked = FALSE;
            }
            return TRUE;
        case IDC_BR_INPUT:
        case IDM_INPUT:
            browse(IDC_INPUT);
            return TRUE;
        case IDC_BR_KEY:
        case IDM_KEY:
            browse(IDC_KEY);
            return TRUE;
        case IDC_BR_OUTPUT:
        case IDM_OUTPUT:
            browse(IDC_OUTPUT);
            return TRUE;
        case IDM_PRESET_S:
            set_params(2, 14);
            return TRUE;
        case IDM_PRESET_L:
            set_params(3, 13);
            return TRUE;
        case IDM_PRESET_AUTO:
            if (g_inSize >= 0)
            {
                int rec = (log2ceil((u32)g_inSize) + 7) / 8;
                if (rec < 1)
                    rec = 1;
                if (rec > 15)
                    rec = 15;
                set_params(rec, 16 - rec);
            }
            else
                fail("Select an input file first.");
            return TRUE;
        case IDC_NEWKEY:
        case IDM_NEWKEY:
            new_key();
            return TRUE;
        case IDM_ABOUT:
            about_box();
            return TRUE;
        case IDC_START:
            run_job();
            return TRUE;
        case IDC_STOP:
        case IDCANCEL:          /* Esc: stop a running job, else ignore */
            if (g_busy)
                g_cancel = TRUE;
            return TRUE;
        case IDC_EXIT:
        case IDM_EXIT:
            PostMessage(hDlg, WM_CLOSE, 0, 0);
            return TRUE;
        }
        break;

    case WM_CLOSE:
        if (g_busy)
        {
            g_cancel = TRUE;
            g_exitAfter = TRUE;
        }
        else
            DestroyWindow(hDlg);
        return TRUE;

    case WM_DESTROY:
        if (g_hSymFont)
            DeleteObject(g_hSymFont);
        g_hDlg = NULL;
        PostQuitMessage(0);
        return TRUE;
    }
    return FALSE;
}

/* ---- WinMain ------------------------------------------------------------------------ */

/* SCBWIN [/E | /D] [input [key [output]]] */
static BOOL parse_cmdline(LPSTR p)
{
    char tok[PATHLEN];
    int i, n = 0;

    while (*p)
    {
        while (*p == ' ')
            ++p;
        if (*p == '\0')
            break;
        for (i = 0; *p && *p != ' '; ++p)
            if (i < PATHLEN - 1)
                tok[i++] = *p;
        tok[i] = '\0';
        if (tok[0] == '/' || tok[0] == '-')
        {
            if (tok[1] == 'd' || tok[1] == 'D')
                set_mode(FALSE);
            else if (tok[1] == 'e' || tok[1] == 'E')
                set_mode(TRUE);
            continue;
        }
        AnsiUpper(tok);
        SetDlgItemText(g_hDlg, n == 0 ? IDC_INPUT : n == 1 ? IDC_KEY :
                       IDC_OUTPUT, tok);
        if (++n == 3)
            break;
    }
    if (n > 0)
        refresh_input();
    return n > 0;
}

static BOOL register_classes(void)
{
    WNDCLASS wc;

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = DefDlgProc;
    wc.cbWndExtra = DLGWINDOWEXTRA;
    wc.hInstance = g_hInst;
    wc.hIcon = LoadIcon(g_hInst, "ScbIcon");
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "ScbMain";
    if (!RegisterClass(&wc))
        return FALSE;

    memset(&wc, 0, sizeof(wc));
    wc.hInstance = g_hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.cbWndExtra = 4;

    wc.lpfnWndProc = ProgressWndProc;
    wc.lpszClassName = "ScbProgress";
    if (!RegisterClass(&wc))
        return FALSE;

    wc.lpfnWndProc = BadgeWndProc;
    wc.lpszClassName = "ScbBadge";
    if (!RegisterClass(&wc))
        return FALSE;

    wc.lpfnWndProc = LayoutWndProc;
    wc.lpszClassName = "ScbLayout";
    if (!RegisterClass(&wc))
        return FALSE;

    wc.lpfnWndProc = RatedWndProc;
    wc.lpszClassName = "ScbRated";
    if (!RegisterClass(&wc))
        return FALSE;

    wc.lpfnWndProc = EntropyWndProc;
    wc.lpszClassName = "ScbEntropy";
    wc.hCursor = LoadCursor(NULL, IDC_CROSS);
    wc.hbrBackground = GetStockObject(WHITE_BRUSH);
    return RegisterClass(&wc);
}

int PASCAL WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   LPSTR lpCmdLine, int nCmdShow)
{
    MSG msg;
    FARPROC proc;

    g_hInst = hInstance;
    if (hPrevInstance == NULL && !register_classes())
        return 0;

    SetErrorMode(SEM_FAILCRITICALERRORS);
    g_hbrFace = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
    ctl3d_init();

    proc = MakeProcInstance((FARPROC)MainDlgProc, hInstance);
    if (CreateDialog(hInstance, "MAINDLG", NULL, (DLGPROC)proc) == NULL)
    {
        MessageBox(NULL, "Cannot create the main window.", "SCB",
                   MB_OK | MB_ICONSTOP);
        ctl3d_done();
        return 0;
    }
    center_window(g_hDlg, NULL);
    ShowWindow(g_hDlg, nCmdShow);
    UpdateWindow(g_hDlg);
    SetFocus(GetDlgItem(g_hDlg, parse_cmdline(lpCmdLine) ? IDC_START :
                                                          IDC_INPUT));

    while (GetMessage(&msg, NULL, 0, 0))
    {
        if (g_hDlg == NULL || !IsDialogMessage(g_hDlg, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

    FreeProcInstance(proc);
    ctl3d_done();
    DeleteObject(g_hbrFace);
    return (int)msg.wParam;
}
