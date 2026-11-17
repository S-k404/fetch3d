/*
 * fetch3d — a 3D spinning Apple-logo fetch for macOS
 *
 * Best of both worlds:
 *   - the rotating 3D ASCII relief of areofyl/fetch (Linux-only, ISC)
 *   - native macOS system info like iFetch, via sysctl/mach (no deps)
 *
 * Original implementation inspired by donut.c and areofyl/fetch's
 * char-density-as-heightmap idea. Single file, no third-party dependencies.
 *
 * build:   make   (or: cc -O2 -o fetch3d fetch3d.c -lm -framework CoreGraphics; Linux: leave off the framework)
 * run:     ./fetch3d            (any key or Ctrl-C stops)
 * flags:   -s <f> speed | --frames <n> | --size <f> | --no-info
 *          --no-color | --rotate-y | -h
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <termios.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#ifdef __APPLE__
#include <sys/types.h>
#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/mount.h>
#include <mach/mach.h>
#include <CoreGraphics/CoreGraphics.h>
#else
#include <sys/sysinfo.h>
#include <sys/statvfs.h>
#endif

/* ------------------------------------------------------------------ */
/* logo: classic Apple ASCII (fastfetch/neofetch style), 6 color bands */

static const char *LOGO[] = {
    "                    'c.",
    "                 ,xNMM.",
    "               .OMMMMo",
    "               OMMM0,",
    "     .;loddo:' loolloddol;.",
    "   cKMMMMMMMMMMNWMMMMMMMMMM0:",
    " .KMMMMMMMMMMMMMMMMMMMMMMMWd.",
    " XMMMMMMMMMMMMMMMMMMMMMMMX.",
    ";MMMMMMMMMMMMMMMMMMMMMMMM:",
    ":MMMMMMMMMMMMMMMMMMMMMMMM:",
    ".MMMMMMMMMMMMMMMMMMMMMMMMX.",
    " kMMMMMMMMMMMMMMMMMMMMMMMMWd.",
    " .XMMMMMMMMMMMMMMMMMMMMMMMMMMk",
    "  .XMMMMMMMMMMMMMMMMMMMMMMMMK.",
    "    kMMMMMMMMMMMMMMMMMMMMMMd",
    "     ;KMMMMMMMWXXWMMMMMMMk.",
    "       .cooc,.    .,coo:.",
};
#define NLINES ((int)(sizeof(LOGO) / sizeof(LOGO[0])))

/* rgb per band, band per logo line */
static const int BAND_RGB[6][3] = {
    {95, 184, 69}, {247, 201, 72}, {243, 144, 25},
    {226, 59, 59}, {155, 79, 150}, {43, 127, 212},
};
static const int LINE_BAND[NLINES] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3,
                                      4, 4, 4, 5, 5, 5, 5};
/* 256-color fallback for terminals without truecolor (e.g. Terminal.app) */
static const int BAND_256[6] = {71, 220, 208, 167, 133, 68};
static char band_esc[6][32];

static void init_colors(void) {
    const char *ct = getenv("COLORTERM");
    int tc = ct && (strstr(ct, "truecolor") || strstr(ct, "24bit"));
    int b;
    for (b = 0; b < 6; b++) {
        if (tc)
            snprintf(band_esc[b], sizeof(band_esc[b]), "\x1b[38;2;%d;%d;%dm",
                     BAND_RGB[b][0], BAND_RGB[b][1], BAND_RGB[b][2]);
        else
            snprintf(band_esc[b], sizeof(band_esc[b]), "\x1b[38;5;%dm",
                     BAND_256[b]);
    }
}

static double char_weight(char ch) {
    switch (ch) {
    case ' ': return 0.00; case '\'': return 0.15; case '.': return 0.18;
    case ',': return 0.20; case ':': return 0.30;  case ';': return 0.35;
    case 'l': return 0.42; case 'c': return 0.50;  case 'x': return 0.50;
    case 'o': return 0.55; case 'k': return 0.60;  case 'd': return 0.62;
    case '0': return 0.68; case 'O': return 0.72;  case 'K': return 0.78;
    case 'X': return 0.80; case 'N': return 0.85;  case 'W': return 0.88;
    case 'M': return 1.00; default:  return 0.50;
    }
}

/* ------------------------------------------------------------------ */
/* point cloud                                                         */

typedef struct {
    double x, y, z, nx, ny, nz;
    int band;
} Pt;

#define MAXPTS 8192
static Pt pts[MAXPTS];
static int npts = 0;

/* height field (rounded slab profile) sampled bilinearly */
static int g_rows, g_cols;
static double Hgt[64][64];

static double hsamp(double fx, double fy) {
    int x0, y0, x1, y1;
    double tx, ty, a, b;
    if (fx < 0) fx = 0;
    if (fy < 0) fy = 0;
    if (fx > g_cols - 1) fx = g_cols - 1;
    if (fy > g_rows - 1) fy = g_rows - 1;
    x0 = (int)fx; y0 = (int)fy;
    tx = fx - x0; ty = fy - y0;
    x1 = x0 + 1 < g_cols ? x0 + 1 : x0;
    y1 = y0 + 1 < g_rows ? y0 + 1 : y0;
    a = Hgt[y0][x0] * (1 - tx) + Hgt[y0][x1] * tx;
    b = Hgt[y1][x0] * (1 - tx) + Hgt[y1][x1] * tx;
    return a * (1 - ty) + b * ty;
}

static double dmin(double a, double b) { return a < b ? a : b; }

static void build_points(double scale) {
    int rows = NLINES, cols = 0, r, c, s, oi, oj;
    static double w[64][64], dist[64][64];
    static const double off[2] = {-0.25, 0.25};
    const double THICK = 3.6;

    for (r = 0; r < rows; r++) {
        int len = (int)strlen(LOGO[r]);
        if (len > cols) cols = len;
    }
    for (r = 0; r < rows; r++)
        for (c = 0; c < cols; c++)
            w[r][c] = c < (int)strlen(LOGO[r]) ? char_weight(LOGO[r][c]) : 0.0;
    g_rows = rows; g_cols = cols;

    /* chamfer distance-to-silhouette-edge (two passes) */
    for (r = 0; r < rows; r++)
        for (c = 0; c < cols; c++)
            dist[r][c] = w[r][c] > 0 ? 1e9 : 0.0;
    for (r = 0; r < rows; r++)
        for (c = 0; c < cols; c++) {
            if (r > 0) dist[r][c] = dmin(dist[r][c], dist[r - 1][c] + 1.0);
            if (c > 0) dist[r][c] = dmin(dist[r][c], dist[r][c - 1] + 1.0);
            if (r > 0 && c > 0)
                dist[r][c] = dmin(dist[r][c], dist[r - 1][c - 1] + 1.4);
            if (r > 0 && c < cols - 1)
                dist[r][c] = dmin(dist[r][c], dist[r - 1][c + 1] + 1.4);
        }
    for (r = rows - 1; r >= 0; r--)
        for (c = cols - 1; c >= 0; c--) {
            if (r < rows - 1) dist[r][c] = dmin(dist[r][c], dist[r + 1][c] + 1.0);
            if (c < cols - 1) dist[r][c] = dmin(dist[r][c], dist[r][c + 1] + 1.0);
            if (r < rows - 1 && c < cols - 1)
                dist[r][c] = dmin(dist[r][c], dist[r + 1][c + 1] + 1.4);
            if (r < rows - 1 && c > 0)
                dist[r][c] = dmin(dist[r][c], dist[r + 1][c - 1] + 1.4);
        }

    /* inflate: height rises like a dome over ~3 cells from the edge,
       textured slightly by glyph density */
    for (r = 0; r < rows; r++)
        for (c = 0; c < cols; c++) {
            if (w[r][c] <= 0) { Hgt[r][c] = 0; continue; }
            {
                double dn = dist[r][c] / 3.0;
                if (dn > 1.0) dn = 1.0;
                Hgt[r][c] = (0.75 + 0.30 * w[r][c]) * sqrt(dn);
            }
        }

    /* two-sided sub-sampled point cloud: front & back surfaces */
    npts = 0;
    for (r = 0; r < rows; r++)
        for (c = 0; c < cols; c++) {
            if (w[r][c] <= 0) continue;
            for (oj = 0; oj < 2; oj++)
                for (oi = 0; oi < 2; oi++) {
                    double fx = c + off[oi], fy = r + off[oj];
                    double hv = hsamp(fx, fy);
                    double gx, gy;
                    if (hv < 0.12) continue;
                    gx = hsamp(fx - 0.6, fy) - hsamp(fx + 0.6, fy);
                    gy = hsamp(fx, fy - 0.6) - hsamp(fx, fy + 0.6);
                    for (s = 0; s < 2; s++) {
                        double side = s == 0 ? 1.0 : -1.0;
                        double nx = THICK * gx / 1.2;
                        double ny = THICK * gy / 2.4;
                        double nz = side;
                        double nl = sqrt(nx * nx + ny * ny + 1.0);
                        if (npts >= MAXPTS) return;
                        pts[npts].x = (fx - cols / 2.0) * scale;
                        pts[npts].y = (fy - rows / 2.0) * 2.0 * scale;
                        pts[npts].z = side * hv * THICK * scale;
                        pts[npts].nx = nx / nl;
                        pts[npts].ny = ny / nl;
                        pts[npts].nz = nz / nl;
                        pts[npts].band = LINE_BAND[r];
                        npts++;
                    }
                }
        }
}

/* ------------------------------------------------------------------ */
/* system info                                                         */

typedef struct {
    char key[24];
    char val[192];
    int pal; /* 0 normal, 1 palette row (dim), 2 palette row (bright) */
} Info;

static Info info[26];
static int ninfo = 0;
static int g_color = 1;
static char g_user[64] = "user", g_host[128] = "mac";

static void add_info(const char *k, const char *fmt, ...) {
    va_list ap;
    if (ninfo >= 26) return;
    info[ninfo].pal = 0;
    snprintf(info[ninfo].key, sizeof(info[ninfo].key), "%s", k);
    va_start(ap, fmt);
    vsnprintf(info[ninfo].val, sizeof(info[ninfo].val), fmt, ap);
    va_end(ap);
    ninfo++;
}

static void add_pal(int which) {
    if (ninfo >= 26 || !g_color) return;
    info[ninfo].key[0] = 0;
    info[ninfo].val[0] = 0;
    info[ninfo].pal = which;
    ninfo++;
}

/* dim group separator line */
static void add_sep(void) {
    if (ninfo >= 26) return;
    info[ninfo].key[0] = 0;
    info[ninfo].val[0] = 0;
    info[ninfo].pal = 3;
    ninfo++;
}

#ifdef __APPLE__
static const char *pct_esc(double p) {
    if (!g_color) return "";
    if (p >= 85) return "\x1b[31m";
    if (p >= 60) return "\x1b[33m";
    return "\x1b[32m";
}
#define PCT_END (g_color ? "\x1b[0m" : "")
#endif

static void fmt_bytes(double b, char *out, size_t n) {
    if (b >= 1099511627776.0) snprintf(out, n, "%.2f TiB", b / 1099511627776.0);
    else if (b >= 1073741824.0) snprintf(out, n, "%.2f GiB", b / 1073741824.0);
    else snprintf(out, n, "%.0f MiB", b / 1048576.0);
}

static void fmt_uptime(long secs, char *out, size_t n) {
    long d = secs / 86400, h = (secs % 86400) / 3600, m = (secs % 3600) / 60;
    char part[48];
    out[0] = 0;
    if (d > 0) {
        snprintf(part, sizeof(part), "%ld day%s, ", d, d == 1 ? "" : "s");
        strncat(out, part, n - strlen(out) - 1);
    }
    if (h > 0 || d > 0) {
        snprintf(part, sizeof(part), "%ld hour%s, ", h, h == 1 ? "" : "s");
        strncat(out, part, n - strlen(out) - 1);
    }
    snprintf(part, sizeof(part), "%ld min%s", m, m == 1 ? "" : "s");
    strncat(out, part, n - strlen(out) - 1);
}

static void get_title(void) {
    const char *u = getenv("USER");
    char *dot;
    if (u) snprintf(g_user, sizeof(g_user), "%s", u);
    if (gethostname(g_host, sizeof(g_host)) != 0) snprintf(g_host, sizeof(g_host), "mac");
    g_host[sizeof(g_host) - 1] = 0;
    dot = strchr(g_host, '.');
    if (dot) *dot = 0;
}

#ifdef __APPLE__
static int count_dir(const char *path) {
    DIR *d = opendir(path);
    struct dirent *e;
    int n = 0;
    if (!d) return 0;
    while ((e = readdir(d)))
        if (e->d_name[0] != '.') n++;
    closedir(d);
    return n;
}
#endif

static void get_local_ip(char *out, size_t n) {
    struct ifaddrs *ifs = NULL, *p;
    out[0] = 0;
    if (getifaddrs(&ifs) != 0) return;
    for (p = ifs; p; p = p->ifa_next) {
        if (p->ifa_addr && p->ifa_addr->sa_family == AF_INET &&
            strncmp(p->ifa_name, "lo", 2) != 0) {
            struct sockaddr_in *sa = (struct sockaddr_in *)p->ifa_addr;
            char ip[64];
            int bits = 0;
            inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof(ip));
            if (p->ifa_netmask) {
                uint32_t m = ntohl(
                    ((struct sockaddr_in *)p->ifa_netmask)->sin_addr.s_addr);
                while (m & 0x80000000u) { bits++; m <<= 1; }
            }
            if (bits > 0)
                snprintf(out, n, "%s/%d (%s)", ip, bits, p->ifa_name);
            else
                snprintf(out, n, "%s (%s)", ip, p->ifa_name);
            break;
        }
    }
    freeifaddrs(ifs);
}

/* run a command, grab first output line, trimmed; empty string on failure */
#ifdef __APPLE__
static void popen_line(const char *cmd, char *out, size_t n) {
    FILE *f = popen(cmd, "r");
    out[0] = 0;
    if (!f) return;
    if (fgets(out, (int)n, f)) {
        size_t l = strlen(out);
        while (l > 0 && (out[l - 1] == '\n' || out[l - 1] == '\r' ||
                         out[l - 1] == ' '))
            out[--l] = 0;
    }
    pclose(f);
}
#endif

#ifdef __APPLE__
static void sysctl_str(const char *name, char *out, size_t n) {
    size_t len = n;
    out[0] = 0;
    if (sysctlbyname(name, out, &len, NULL, 0) != 0) out[0] = 0;
}

static const char *macos_name(const char *ver) {
    int major = atoi(ver);
    switch (major) {
    case 26: return "Tahoe";
    case 15: return "Sequoia";
    case 14: return "Sonoma";
    case 13: return "Ventura";
    case 12: return "Monterey";
    case 11: return "Big Sur";
    default: return "";
    }
}

static long uptime_secs(void) {
    struct timeval boot;
    size_t len = sizeof(boot);
    int mib[2] = {CTL_KERN, KERN_BOOTTIME};
    if (sysctl(mib, 2, &boot, &len, NULL, 0) != 0) return 0;
    return (long)(time(NULL) - boot.tv_sec);
}

static void mem_usage(double *used, double *total) {
    uint64_t memsize = 0;
    size_t len = sizeof(memsize);
    vm_size_t pgsz = 0;
    vm_statistics64_data_t vm;
    mach_msg_type_number_t cnt = HOST_VM_INFO64_COUNT;
    *used = *total = 0;
    if (sysctlbyname("hw.memsize", &memsize, &len, NULL, 0) == 0)
        *total = (double)memsize;
    host_page_size(mach_host_self(), &pgsz);
    if (host_statistics64(mach_host_self(), HOST_VM_INFO64,
                          (host_info64_t)&vm, &cnt) == KERN_SUCCESS)
        *used = ((double)vm.active_count + (double)vm.wire_count +
                 (double)vm.compressor_page_count) * (double)pgsz;
}

static void gather_info(void) {
    char buf[256], b1[96], b2[96];
    struct utsname u;
    double used, total;
    int pkgs, casks;
    size_t len;
    static int s_init = 0;
    static char s_shell[96], s_gpu[160], s_disp[96], s_batt[128];
    static time_t s_batt_t = 0;

    ninfo = 0;
    get_title();
    memset(&u, 0, sizeof(u));
    uname(&u);

    /* OS: macOS Tahoe 26.5.2 (25F84) arm64 */
    sysctl_str("kern.osproductversion", buf, sizeof(buf));
    sysctl_str("kern.osversion", b1, sizeof(b1));
    if (buf[0]) {
        const char *nm = macos_name(buf);
        add_info("OS", "macOS%s%s %s%s%s%s %s", nm[0] ? " " : "", nm, buf,
                 b1[0] ? " (" : "", b1, b1[0] ? ")" : "", u.machine);
    } else add_info("OS", "macOS %s", u.machine);

    sysctl_str("hw.model", buf, sizeof(buf));
    if (buf[0]) add_info("Host", "%s", buf);

    add_info("Kernel", "%s %s", u.sysname, u.release);

    fmt_uptime(uptime_secs(), b1, sizeof(b1));
    add_info("Uptime", "%s", b1);

    pkgs = count_dir("/opt/homebrew/Cellar") + count_dir("/usr/local/Cellar");
    casks = count_dir("/opt/homebrew/Caskroom") +
            count_dir("/usr/local/Caskroom");
    if (pkgs > 0 && casks > 0)
        add_info("Packages", "%d (brew), %d (brew-cask)", pkgs, casks);
    else if (pkgs > 0) add_info("Packages", "%d (brew)", pkgs);

    add_sep();

    /* Shell with version (cached) */
    if (!s_init) {
        const char *sh = getenv("SHELL");
        s_shell[0] = 0;
        if (sh) {
            const char *base = strrchr(sh, '/');
            char cmd[160], line[160];
            base = base ? base + 1 : sh;
            snprintf(cmd, sizeof(cmd), "%s --version 2>/dev/null", sh);
            popen_line(cmd, line, sizeof(line));
            if (line[0]) {
                char n1[64], n2[64];
                if (sscanf(line, "%63s %63s", n1, n2) == 2 &&
                    n2[0] >= '0' && n2[0] <= '9')
                    snprintf(s_shell, sizeof(s_shell), "%s %s", n1, n2);
            }
            if (!s_shell[0]) snprintf(s_shell, sizeof(s_shell), "%s", base);
        }
    }
    if (s_shell[0]) add_info("Shell", "%s", s_shell);

    /* Display via CoreGraphics (cached) */
    if (!s_init) {
        CGDirectDisplayID did = CGMainDisplayID();
        CGDisplayModeRef mode = CGDisplayCopyDisplayMode(did);
        s_disp[0] = 0;
        if (mode) {
            size_t pw = CGDisplayModeGetPixelWidth(mode);
            size_t ph = CGDisplayModeGetPixelHeight(mode);
            double hz = CGDisplayModeGetRefreshRate(mode);
            if (pw > 0) {
                if (hz > 0)
                    snprintf(s_disp, sizeof(s_disp), "%zux%zu @ %.0f Hz",
                             pw, ph, hz);
                else
                    snprintf(s_disp, sizeof(s_disp), "%zux%zu", pw, ph);
            }
            CGDisplayModeRelease(mode);
        }
    }
    if (s_disp[0]) add_info("Display", "%s", s_disp);

    {
        const char *tp = getenv("TERM_PROGRAM");
        const char *tv = getenv("TERM_PROGRAM_VERSION");
        if (tp && tv) add_info("Terminal", "%s %s", tp, tv);
        else if (tp) add_info("Terminal", "%s", tp);
    }

    add_info("WM", "Quartz Compositor");
    /* Theme: Dark/Light (cached) */
    {
        static char s_theme[16];
        if (!s_init) {
            char line[64];
            popen_line("defaults read -g AppleInterfaceStyle 2>/dev/null",
                       line, sizeof(line));
            snprintf(s_theme, sizeof(s_theme), "%s",
                     strstr(line, "Dark") ? "Dark" : "Light");
        }
        add_info("Theme", "%s", s_theme);
    }

    add_sep();

    /* CPU: brand (P+E cores) */
    sysctl_str("machdep.cpu.brand_string", buf, sizeof(buf));
    {
        int ncpu = 0, pc = 0, ec = 0;
        len = sizeof(ncpu);
        sysctlbyname("hw.ncpu", &ncpu, &len, NULL, 0);
        len = sizeof(pc);
        sysctlbyname("hw.perflevel0.physicalcpu", &pc, &len, NULL, 0);
        len = sizeof(ec);
        sysctlbyname("hw.perflevel1.physicalcpu", &ec, &len, NULL, 0);
        if (buf[0] && pc > 0 && ec > 0)
            add_info("CPU", "%s (%d+%d)", buf, pc, ec);
        else if (buf[0]) add_info("CPU", "%s (%d)", buf, ncpu);
    }

    /* GPU: brand (cores) [Integrated] via ioreg (cached) */
    if (!s_init) {
        s_gpu[0] = 0;
        if (buf[0] && strncmp(buf, "Apple", 5) == 0) {
            char line[160];
            popen_line("ioreg -rc AGXAccelerator -d1 2>/dev/null | grep "
                       "gpu-core-count", line, sizeof(line));
            {
                const char *eq = strrchr(line, '=');
                int cores = eq ? atoi(eq + 1) : 0;
                if (cores > 0)
                    snprintf(s_gpu, sizeof(s_gpu), "%s (%d) [Integrated]",
                             buf, cores);
                else
                    snprintf(s_gpu, sizeof(s_gpu), "%s [Integrated]", buf);
            }
        }
    }
    if (s_gpu[0]) add_info("GPU", "%s", s_gpu);

    mem_usage(&used, &total);
    if (total > 0) {
        double p = 100.0 * used / total;
        fmt_bytes(used, b1, sizeof(b1));
        fmt_bytes(total, b2, sizeof(b2));
        add_info("Memory", "%s / %s %s(%.0f%%)%s", b1, b2, pct_esc(p), p,
                 PCT_END);
    }

    /* Swap */
    {
        struct xsw_usage xsw;
        len = sizeof(xsw);
        if (sysctlbyname("vm.swapusage", &xsw, &len, NULL, 0) == 0) {
            if (xsw.xsu_used == 0) add_info("Swap", "Unused");
            else {
                fmt_bytes((double)xsw.xsu_used, b1, sizeof(b1));
                fmt_bytes((double)xsw.xsu_total, b2, sizeof(b2));
                add_info("Swap", "%s / %s", b1, b2);
            }
        }
    }

    {
        struct statfs fs;
        if (statfs("/", &fs) == 0) {
            double tot = (double)fs.f_blocks * (double)fs.f_bsize;
            double freeb = (double)fs.f_bavail * (double)fs.f_bsize;
            double p = tot > 0 ? 100.0 * (tot - freeb) / tot : 0;
            fmt_bytes(tot - freeb, b1, sizeof(b1));
            fmt_bytes(tot, b2, sizeof(b2));
            add_info("Disk (/)", "%s / %s %s(%.0f%%)%s - %s", b1, b2,
                     pct_esc(p), p, PCT_END, fs.f_fstypename);
        }
    }

    add_sep();

    get_local_ip(buf, sizeof(buf));
    if (buf[0]) add_info("Local IP", "%s", buf);

    /* Battery via pmset (cached 30s) */
    if (!s_init || time(NULL) - s_batt_t > 30) {
        char line[256];
        s_batt[0] = 0;
        s_batt_t = time(NULL);
        popen_line("pmset -g batt 2>/dev/null | grep -o "
                   "'[0-9]*%.*' | head -1", line, sizeof(line));
        if (line[0]) {
            int pct = atoi(line);
            const char *st = "";
            if (strstr(line, "discharging")) st = " [Discharging]";
            else if (strstr(line, "charging")) st = " [Charging]";
            else if (strstr(line, "charged")) st = " [Charged]";
            else if (strstr(line, "AC")) st = " [AC Power]";
            snprintf(s_batt, sizeof(s_batt), "%s%d%%%s%s",
                     g_color ? (pct >= 60 ? "\x1b[32m"
                                          : pct >= 30 ? "\x1b[33m"
                                                      : "\x1b[31m")
                             : "",
                     pct, g_color ? "\x1b[0m" : "", st);
        }
    }
    if (s_batt[0]) add_info("Battery", "%s", s_batt);

    {
        const char *lc = getenv("LANG");
        if (lc && lc[0]) add_info("Locale", "%s", lc);
    }

    add_info("", "");
    add_pal(1);
    add_pal(2);
    s_init = 1;
}

#else /* Linux test build */

static void gather_info(void) {
    struct utsname u;
    char b1[64], b2[64];
    ninfo = 0;
    get_title();
    add_info("OS", "Linux (test build)");
    if (uname(&u) == 0) add_info("Kernel", "%s %s", u.sysname, u.release);
    add_sep();
    {
        struct sysinfo si;
        if (sysinfo(&si) == 0) {
            fmt_uptime(si.uptime, b1, sizeof(b1));
            add_info("Uptime", "%s", b1);
            fmt_bytes((double)(si.totalram - si.freeram) * si.mem_unit, b1,
                      sizeof(b1));
            fmt_bytes((double)si.totalram * si.mem_unit, b2, sizeof(b2));
            add_info("Memory", "%s / %s", b1, b2);
        }
    }
    {
        struct statvfs fs;
        if (statvfs("/", &fs) == 0) {
            double tot = (double)fs.f_blocks * (double)fs.f_frsize;
            double freeb = (double)fs.f_bavail * (double)fs.f_frsize;
            fmt_bytes(tot - freeb, b1, sizeof(b1));
            fmt_bytes(tot, b2, sizeof(b2));
            add_info("Disk", "%s / %s", b1, b2);
        }
    }
    {
        char ip[128];
        get_local_ip(ip, sizeof(ip));
        if (ip[0]) add_info("Local IP", "%s", ip);
    }
    add_info("", "");
    add_pal(1);
    add_pal(2);
}
#endif

/* ------------------------------------------------------------------ */
/* terminal                                                            */

static struct termios saved_tio;
static int tio_saved = 0;

static void term_restore(void) {
    if (tio_saved) tcsetattr(STDIN_FILENO, TCSANOW, &saved_tio);
    /* show cursor, leave alt screen */
    (void)!write(STDOUT_FILENO, "\x1b[?25h\x1b[?1049l", 14);
}

static void on_signal(int sig) {
    (void)sig;
    term_restore();
    _exit(0);
}

static void term_setup(void) {
    struct termios tio;
    if (tcgetattr(STDIN_FILENO, &saved_tio) == 0) {
        tio_saved = 1;
        tio = saved_tio;
        tio.c_lflag &= (tcflag_t)~(ICANON | ECHO);
        tio.c_cc[VMIN] = 0;
        tio.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &tio);
    }
    atexit(term_restore);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    /* alt screen, hide cursor */
    (void)!write(STDOUT_FILENO, "\x1b[?1049h\x1b[?25l", 14);
}

static int key_pressed(void) {
    char c;
    return read(STDIN_FILENO, &c, 1) == 1;
}

/* ------------------------------------------------------------------ */
/* renderer                                                            */

static const char RAMP[] = ".,-~:;=!*#$@";
#define NRAMP ((int)sizeof(RAMP) - 1)

#define MAXW 100
#define MAXH 40

int main(int argc, char **argv) {
    double speed = 1.0, scale = 1.0;
    long max_frames = -1;
    int show_info = 1, use_color = 1, rotate_y_only = 0;
    int i;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-s") || !strcmp(argv[i], "--speed")) {
            if (++i < argc) speed = atof(argv[i]);
        } else if (!strcmp(argv[i], "--size")) {
            if (++i < argc) scale = atof(argv[i]);
        } else if (!strcmp(argv[i], "--frames")) {
            if (++i < argc) max_frames = atol(argv[i]);
        } else if (!strcmp(argv[i], "--no-info")) {
            show_info = 0;
        } else if (!strcmp(argv[i], "--no-color")) {
            use_color = 0;
        } else if (!strcmp(argv[i], "--rotate-y")) {
            rotate_y_only = 1;
        } else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            printf("fetch3d — 3D spinning Apple logo with system info\n"
                   "  -s, --speed <f>   rotation speed (default 1.0)\n"
                   "      --size <f>    logo scale (default 1.0)\n"
                   "      --frames <n>  stop after n frames\n"
                   "      --no-info     logo only\n"
                   "      --no-color    monochrome\n"
                   "      --rotate-y    no x-axis wobble\n");
            return 0;
        }
    }
    if (speed <= 0) speed = 1.0;
    if (scale <= 0.1 || scale > 3.0) scale = 1.0;
    g_color = use_color;

    init_colors();
    build_points(scale);
    gather_info();

    int interactive = isatty(STDOUT_FILENO);
    if (interactive) term_setup();

    static double zb[MAXH][MAXW];
    static char ch[MAXH][MAXW];
    static signed char cb[MAXH][MAXW];
    static char out[MAXH * MAXW * 24 + 4096];

    const double lx = -0.45, ly = -0.60, lz = 0.66; /* top-left light */
    double A = 0.0;
    long frame = 0;
    time_t last_refresh = time(NULL);

    int RW = (int)(46 * scale), RH = (int)(26 * scale);
    if (RW > MAXW) RW = MAXW;
    if (RH > MAXH) RH = MAXH;

    for (;;) {
        double ax, ca, sa, cx, sx_;
        int r, c;

        if (interactive && key_pressed()) break;
        if (max_frames >= 0 && frame >= max_frames) break;

        /* live refresh of uptime/memory every 2s */
        if (time(NULL) - last_refresh >= 2) {
            gather_info();
            last_refresh = time(NULL);
        }

        A += 0.055 * speed;
        ax = rotate_y_only ? 0.0 : (0.28 * sin(A * 0.6) - 0.12);
        ca = cos(A); sa = sin(A);
        cx = cos(ax); sx_ = sin(ax);

        for (r = 0; r < RH; r++)
            for (c = 0; c < RW; c++) {
                zb[r][c] = -1e9;
                ch[r][c] = ' ';
                cb[r][c] = -1;
            }

        for (i = 0; i < npts; i++) {
            Pt *p = &pts[i];
            /* rotate Y then X */
            double X = p->x * ca + p->z * sa;
            double Z = -p->x * sa + p->z * ca;
            double Y = p->y * cx - Z * sx_;
            double Z2 = p->y * sx_ + Z * cx;
            double nx = p->nx * ca + p->nz * sa;
            double nz0 = -p->nx * sa + p->nz * ca;
            double ny = p->ny * cx - nz0 * sx_;
            double nz = p->ny * sx_ + nz0 * cx;

            /* camera on +z looking down -z: larger Z2 = nearer */
            double persp = 30.0 / (34.0 - Z2);
            int sx = (int)lround(RW / 2.0 + X * persp * 1.15);
            int sy = (int)lround(RH / 2.0 + Y * persp * 0.52);
            if (sx < 0 || sx >= RW || sy < 0 || sy >= RH) continue;
            if (Z2 <= zb[sy][sx]) continue;
            zb[sy][sx] = Z2;

            {
                double diff = nx * lx + ny * ly + nz * lz;
                double hz = lz + 1.0; /* half vector with viewer (0,0,1) */
                double hl = sqrt(lx * lx + ly * ly + hz * hz);
                double spec = (nx * lx + ny * ly + nz * hz) / hl;
                double dq, L;
                if (diff < 0) diff = 0;
                if (spec < 0) spec = 0;
                spec = pow(spec, 14.0);
                L = 0.14 + 0.80 * diff + 0.45 * spec;
                /* depth cue: far side of the solid falls into shadow */
                dq = Z2 / 14.0;
                if (dq > 1.0) dq = 1.0;
                if (dq < -1.0) dq = -1.0;
                L *= 0.70 + 0.30 * dq;
                if (L > 1.0) L = 1.0;
                if (L < 0.02) L = 0.02;
                {
                    int ri = (int)(L * NRAMP);
                    if (ri >= NRAMP) ri = NRAMP - 1;
                    ch[sy][sx] = RAMP[ri];
                    cb[sy][sx] = (signed char)p->band;
                }
            }
        }

        /* compose frame */
        {
            char *o = out;
            int last_band = -2;
            o += sprintf(o, "\x1b[H");
            for (r = 0; r < RH; r++) {
                for (c = 0; c < RW; c++) {
                    int b = cb[r][c];
                    if (use_color && b != last_band) {
                        if (b < 0)
                            o += sprintf(o, "\x1b[0m");
                        else
                            o += sprintf(o, "%s", band_esc[b]);
                        last_band = b;
                    }
                    *o++ = ch[r][c];
                }
                if (use_color) { o += sprintf(o, "\x1b[0m"); last_band = -2; }
                if (show_info) {
                    int total = ninfo + 2;
                    int start = (RH - total) / 2;
                    int ir;
                    if (start < 0) start = 0;
                    ir = r - start;
                    if (ir == 0) {
                        o += sprintf(o,
                                     g_color
                                         ? "  \x1b[1;32m%s\x1b[0m@\x1b[1;32m%s\x1b[0m"
                                         : "  %s@%s",
                                     g_user, g_host);
                    } else if (ir == 1) {
                        int dn = (int)(strlen(g_user) + 1 + strlen(g_host));
                        int k;
                        if (dn > 34) dn = 34;
                        o += sprintf(o, "  ");
                        for (k = 0; k < dn; k++) *o++ = '-';
                    } else if (ir >= 2 && ir - 2 < ninfo) {
                        Info *in = &info[ir - 2];
                        if (in->pal == 3) {
                            o += sprintf(o,
                                         g_color
                                             ? "  \x1b[2m--------------------\x1b[0m"
                                             : "  --------------------");
                        } else if (in->pal) {
                            int k, base = in->pal == 1 ? 40 : 100;
                            o += sprintf(o, "  ");
                            for (k = 0; k < 8; k++)
                                o += sprintf(o, "\x1b[%dm   ", base + k);
                            o += sprintf(o, "\x1b[0m");
                        } else if (in->key[0]) {
                            o += sprintf(o,
                                         g_color ? "  \x1b[1;33m%s\x1b[0m: %s"
                                                 : "  %s: %s",
                                         in->key, in->val);
                        }
                    }
                }
                o += sprintf(o, "\x1b[K\n");
            }
            (void)!write(STDOUT_FILENO, out, (size_t)(o - out));
        }

        frame++;
        usleep(66000);
    }

    return 0;
}
