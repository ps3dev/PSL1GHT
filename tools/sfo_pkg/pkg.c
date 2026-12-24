/* pkg.c - PS3 PKG file utility (C implementation of pkg.py)
 *
 * Supports the same options as pkg.py:
 *   pkg <directory> [outfile]          (pack, requires --contentid)
 *   pkg -l / --list <pkgfile>          (list)
 *   pkg -x / --extract <pkgfile>       (extract)
 *   pkg -c / --contentid <id>
 *   pkg -d / --debug
 *   pkg -v / --version
 *   pkg -h / --help
 */

#define _FILE_OFFSET_BITS 64

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <getopt.h>
#include <errno.h>

#define PS3PKG_APP_VERSION "0.6"

#ifdef _WIN32
# include <windows.h>
# include <direct.h>
# include <io.h>
# define PATH_SEP '\\'
# define MKDIR(p) _mkdir(p)
# define FSEEK64(fp, off) _fseeki64(fp, (__int64)(off), SEEK_SET)
#else
# include <sys/stat.h>
# include <sys/types.h>
# include <dirent.h>
# define PATH_SEP '/'
# define MKDIR(p) mkdir(p, 0755)
# define FSEEK64(fp, off) fseeko(fp, (off_t)(off), SEEK_SET)
#endif

#include "sha1.h"

/* ------------------------------------------------------------------ */
/* Constants                                                            */
/* ------------------------------------------------------------------ */
#define TYPE_NPDRMSELF      0x1
#define TYPE_RAW            0x3
#define TYPE_DIRECTORY      0x4
#define TYPE_OVERWRITE_ALLOWED 0x80000000U

#define PKG_MAGIC           0x7F504B47U

/* Sizes of on-disk structures */
#define PKG_HDR_SIZE        0x80
#define PKG_META_SIZE       0x40
#define PKG_FILE_HDR_SIZE   0x20
#define PKG_DIGEST_SIZE     0x10
#define SELF_HDR_SIZE       0x68   /* 104 bytes */
#define SELF_APPINFO_SIZE   0x18   /* 24 bytes */
#define EBOOT_META_SIZE     0x80

/* ------------------------------------------------------------------ */
/* Debug flag                                                           */
/* ------------------------------------------------------------------ */
static int g_debug = 0;

/* ------------------------------------------------------------------ */
/* Big-endian read/write helpers                                        */
/* ------------------------------------------------------------------ */
static uint32_t rd_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static uint64_t rd_be64(const uint8_t *p)
{
    return ((uint64_t)rd_be32(p) << 32) | rd_be32(p + 4);
}

static void wr_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xff);
}

static void wr_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)(v & 0xff);
}

static void wr_be64(uint8_t *p, uint64_t v)
{
    wr_be32(p,     (uint32_t)(v >> 32));
    wr_be32(p + 4, (uint32_t)(v & 0xffffffffU));
}

/* ------------------------------------------------------------------ */
/* SHA1 helper (produces 20-byte digest)                               */
/* ------------------------------------------------------------------ */
static void SHA1Finalize(struct SHA1Context *ctx, uint8_t *digest)
{
	for(int i = 0; i < 5; i++) {
		*digest++ = ctx->Message_Digest[i] >> 24 & 0xff;
		*digest++ = ctx->Message_Digest[i] >> 16 & 0xff;
		*digest++ = ctx->Message_Digest[i] >> 8 & 0xff;
		*digest++ = ctx->Message_Digest[i] & 0xff;
	}
}

static void sha1_hash(const uint8_t *data, size_t len, uint8_t digest[20])
{
    SHA1Context ctx;
    SHA1Reset(&ctx);
    SHA1Input(&ctx, data, (unsigned)len);
    SHA1Result(&ctx);
    SHA1Finalize(&ctx, digest);
}

/* ------------------------------------------------------------------ */
/* PKG stream cipher                                                    */
/* ------------------------------------------------------------------ */

/* Build a 64-byte context from a 16-byte key:
 *   [key[0..7], key[0..7], key[8..15], key[8..15], 0x00 * 32] */
static void key_to_context(const uint8_t *key, uint8_t ctx[64])
{
    memcpy(ctx,      key,     8);
    memcpy(ctx + 8,  key,     8);
    memcpy(ctx + 16, key + 8, 8);
    memcpy(ctx + 24, key + 8, 8);
    memset(ctx + 32, 0, 32);
}

static void set_context_num(uint8_t ctx[64], uint64_t num)
{
    ctx[0x38] = (uint8_t)(num >> 56);
    ctx[0x39] = (uint8_t)(num >> 48);
    ctx[0x3a] = (uint8_t)(num >> 40);
    ctx[0x3b] = (uint8_t)(num >> 32);
    ctx[0x3c] = (uint8_t)(num >> 24);
    ctx[0x3d] = (uint8_t)(num >> 16);
    ctx[0x3e] = (uint8_t)(num >> 8);
    ctx[0x3f] = (uint8_t)(num);
}

static void manipulate_context(uint8_t ctx[64])
{
    uint64_t num =
        ((uint64_t)ctx[0x38] << 56) | ((uint64_t)ctx[0x39] << 48) |
        ((uint64_t)ctx[0x3a] << 40) | ((uint64_t)ctx[0x3b] << 32) |
        ((uint64_t)ctx[0x3c] << 24) | ((uint64_t)ctx[0x3d] << 16) |
        ((uint64_t)ctx[0x3e] << 8)  |  (uint64_t)ctx[0x3f];
    num++;
    set_context_num(ctx, num);
}

/* XOR-encrypt/decrypt len bytes of input into out (which may be input) using
 * the stream cipher. ctx is updated in-place (counter advances). To process
 * data in parts, all but the last must be a multiple of 0x10 bytes. */
static void pkg_crypt_to(uint8_t ctx[64], uint8_t *out, const uint8_t *input, size_t len)
{
    size_t offset = 0, remaining = len;
    while (remaining > 0) {
        size_t block = remaining > 0x10 ? 0x10 : remaining;
        uint8_t hash[20];
        sha1_hash(ctx, 64, hash);
        for (size_t i = 0; i < block; i++)
            out[offset + i] = hash[i] ^ input[offset + i];
        offset    += block;
        remaining -= block;
        manipulate_context(ctx);
    }
}

/* Same, into a newly allocated buffer (caller must free). NULL on OOM. */
static uint8_t *pkg_crypt(uint8_t ctx[64], const uint8_t *input, size_t len)
{
    uint8_t *out = (uint8_t *)malloc(len);
    if (out) pkg_crypt_to(ctx, out, input, len);
    return out;
}

/* ------------------------------------------------------------------ */
/* Memory helpers (for pack)                                           */
/* ------------------------------------------------------------------ */
static void *xrealloc(void *p, size_t n)
{
    p = realloc(p, n ? n : 1);
    if (!p) { fprintf(stderr, "Out of memory\n"); exit(1); }
    return p;
}

/* Join two parts of a path; sep is put between them unless it is 0 */
static char *path_join(const char *a, char sep, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    char *s = (char *)xrealloc(NULL, la + lb + 2);
    memcpy(s, a, la);
    if (sep) s[la++] = sep;
    memcpy(s + la, b, lb + 1);
    return s;
}

/* ------------------------------------------------------------------ */
/* File header entry (in-memory, not the on-disk layout)               */
/* ------------------------------------------------------------------ */
#define FH_MAX_NAME 256     /* longest name that list and extract show */

typedef struct pkg_file_entry {
    char    *filename;      /* relative path, forward slashes */
    char    *src_path;      /* path to read it from, NULL for directories */
    uint32_t filename_len;
    uint32_t flags;
    uint32_t file_name_off; /* relative to start of data area */
    uint64_t file_off;      /* filled during pack */
    uint64_t file_size;     /* reported size (may differ for NPDRM SELF) */
    uint64_t data_size;     /* size of the file itself */
    uint64_t npd_off;       /* where an NPDRM SELF's EbootMeta goes, or 0 */
    uint8_t  sha1[20];      /* of an NPDRM SELF */
} pkg_file_entry_t;

/* ------------------------------------------------------------------ */
/* File I/O helpers                                                    */
/* ------------------------------------------------------------------ */
static uint8_t *read_file_alloc(const char *path, size_t *out_len)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) { perror(path); return NULL; }
    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len < 0) { fclose(fp); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)len + 1);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = fread(buf, 1, (size_t)len, fp);
    fclose(fp);
    if (rd != (size_t)len) { free(buf); return NULL; }
    buf[len] = 0;
    *out_len = (size_t)len;
    return buf;
}

/* Create all intermediate directories */
static void make_dirs(const char *path)
{
    char tmp[512];
    size_t len = strlen(path);
    if (len >= sizeof(tmp)) return;
    memcpy(tmp, path, len + 1);
    for (size_t i = 1; i < len; i++) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            tmp[i] = '\0';
            MKDIR(tmp);
            tmp[i] = '/';
        }
    }
    MKDIR(tmp);
}

/* ------------------------------------------------------------------ */
/* Directory traversal (for pack)                                      */
/* ------------------------------------------------------------------ */

static pkg_file_entry_t *g_files = NULL;
static int               g_file_count = 0;
static int               g_file_cap = 0;

typedef struct {
    char    *path;
    int      is_dir;
    uint64_t size;
} dir_item_t;

typedef struct {
    dir_item_t *items;
    size_t      count;
    size_t      cap;
} dir_list_t;

static void dir_list_add(dir_list_t *l, char *path, int is_dir, uint64_t size)
{
    if (l->count == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 64;
        l->items = (dir_item_t *)xrealloc(l->items, l->cap * sizeof(*l->items));
    }
    dir_item_t *it = &l->items[l->count++];
    it->path   = path;
    it->is_dir = is_dir;
    it->size   = size;
}

/* Files first, then directories, both alphabetically */
static int dir_item_cmp(const void *pa, const void *pb)
{
    const dir_item_t *a = (const dir_item_t *)pa, *b = (const dir_item_t *)pb;
    if (a->is_dir != b->is_dir) return a->is_dir - b->is_dir;
    return strcmp(a->path, b->path);
}

/* List a folder, leaving out names that start with a dot like pkg.py did.
 * Returns 0 if everything in it could be read. */
#ifdef _WIN32
static int read_dir(const char *folder, char sep, dir_list_t *l)
{
    char *pattern = path_join(folder, sep, "*");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    free(pattern);
    if (h == INVALID_HANDLE_VALUE) {
        fprintf(stderr, "Cannot open: %s\n", folder);
        return -1;
    }
    do {
        if (fd.cFileName[0] == '.') continue;
        dir_list_add(l, path_join(folder, sep, fd.cFileName),
                     (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0,
                     ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow);
    } while (FindNextFileA(h, &fd));
    int ret = GetLastError() == ERROR_NO_MORE_FILES ? 0 : -1;
    if (ret) fprintf(stderr, "Cannot read: %s\n", folder);
    FindClose(h);
    return ret;
}
#else
static int read_dir(const char *folder, char sep, dir_list_t *l)
{
    int ret = 0;
    DIR *dp = opendir(folder);
    if (!dp) { perror(folder); return -1; }

    struct dirent *de;
    while ((errno = 0, de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char *full = path_join(folder, sep, de->d_name);
        struct stat st;
        if (stat(full, &st) != 0) {
            perror(full);
            free(full);
            ret = -1;
            break;
        }
        dir_list_add(l, full, S_ISDIR(st.st_mode) != 0, (uint64_t)st.st_size);
    }
    if (!de && errno) { perror(folder); ret = -1; }
    closedir(dp);
    return ret;
}
#endif

/* Add everything under folder to g_files. Names are relative to the first
 * original_len characters of the path. Returns 0 if no error. */
static int get_files(const char *folder, size_t original_len)
{
    size_t len = strlen(folder);
    char sep = len && (folder[len-1] == '/' || folder[len-1] == '\\') ? 0 : '/';
    dir_list_t l = {0};
    int ret = read_dir(folder, sep, &l);

    if (l.count) qsort(l.items, l.count, sizeof(*l.items), dir_item_cmp);

    for (size_t i = 0; i < l.count; i++) {
        dir_item_t *it = &l.items[i];
        if (ret) { free(it->path); continue; }

        if (g_file_count == g_file_cap) {
            g_file_cap = g_file_cap ? g_file_cap * 2 : 256;
            g_files = (pkg_file_entry_t *)xrealloc(g_files, g_file_cap * sizeof(*g_files));
        }
        pkg_file_entry_t *e = &g_files[g_file_count++];
        memset(e, 0, sizeof(*e));
        e->filename = path_join(it->path + original_len, 0, "");
#ifdef _WIN32
        for (char *c = e->filename; *c; c++)
            if (*c == '\\') *c = '/';
#endif
        e->filename_len = (uint32_t)strlen(e->filename);

        if (it->is_dir) {
            e->flags = TYPE_OVERWRITE_ALLOWED | TYPE_DIRECTORY;
            ret = get_files(it->path, original_len);
            free(it->path);
            continue;
        }

        e->src_path  = it->path;
        e->data_size = e->file_size = it->size;
        if (strcmp(e->filename, "USRDIR/EBOOT.BIN") == 0) {
            e->file_size = ((e->file_size - 0x30 + 63) & ~(uint64_t)63) + 0x30;
            e->flags = TYPE_OVERWRITE_ALLOWED | TYPE_NPDRMSELF;
        } else {
            e->flags = TYPE_OVERWRITE_ALLOWED | TYPE_RAW;
        }
    }
    free(l.items);
    return ret;
}

/* ------------------------------------------------------------------ */
/* Write a pkg_file_header entry into raw bytes (big-endian)           */
/* ------------------------------------------------------------------ */
static void write_file_hdr(uint8_t out[PKG_FILE_HDR_SIZE],
                            const pkg_file_entry_t *e)
{
    wr_be32(out,       e->file_name_off);
    wr_be32(out + 4,   e->filename_len);
    wr_be64(out + 8,   e->file_off);
    wr_be64(out + 16,  e->file_size);
    wr_be32(out + 24,  e->flags);
    wr_be32(out + 28,  0); /* padding */
}

/* ------------------------------------------------------------------ */
/* list_pkg                                                            */
/* ------------------------------------------------------------------ */
static void list_pkg(const char *filename)
{
    size_t data_len;
    uint8_t *data = read_file_alloc(filename, &data_len);
    if (!data) return;

    if (data_len < PKG_HDR_SIZE) {
        fprintf(stderr, "PKG: file too small\n");
        free(data);
        return;
    }

    uint32_t magic       = rd_be32(data);
    uint32_t type        = rd_be32(data + 4);
    uint32_t pkg_info_off = rd_be32(data + 8);
    uint32_t unk1        = rd_be32(data + 12);
    uint32_t head_size   = rd_be32(data + 16);
    uint32_t item_count  = rd_be32(data + 20);
    uint64_t package_size = rd_be64(data + 24);
    uint64_t data_off    = rd_be64(data + 32);
    uint64_t data_size   = rd_be64(data + 40);

    const uint8_t *content_id = data + 48;          /* 0x30 bytes */
    const uint8_t *qa_digest  = data + 48 + 0x30;   /* 0x10 bytes */
    const uint8_t *k_licensee = data + 48 + 0x40;   /* 0x10 bytes */

    /* Compute decrypted K Licensee for display */
    uint8_t ctx[64];
    key_to_context(qa_digest, ctx);
    set_context_num(ctx, 0xFFFFFFFFFFFFFFFFULL);
    uint8_t *licensee_dec = pkg_crypt(ctx, k_licensee, 0x10);

    /* QA_Digest: each byte as uppercase hex without zero-pad (Python %X) */
    char qa_str[33] = {0};
    for (int i = 0; i < 0x10 && i * 2 < 32; i++) {
        /* Stop at first zero byte (nullterm behaviour) */
        if (qa_digest[i] == 0) break;
        char tmp[4];
        snprintf(tmp, sizeof(tmp), "%X", qa_digest[i]);
        strcat(qa_str, tmp);
    }

    /* Content ID: null-terminated string */
    char cid[0x31] = {0};
    memcpy(cid, content_id, 0x30);
    cid[0x30] = '\0';
    /* Null-terminate at first zero */
    for (int i = 0; i < 0x30; i++) { if (!cid[i]) break; }

    printf("[X] Magic: %08x\n", magic);
    printf("[X] Type: %08x\n", type);
    printf("[X] Offset to package info: %08x\n", pkg_info_off);
    printf("[ ] unk1: %08x\n", unk1);
    printf("[X] Head Size: %08x\n", head_size);
    printf("[X] Item Count: %08x\n", item_count);
    printf("[X] Package Size: %016llx\n", (unsigned long long)package_size);
    printf("[X] Data Offset: %016llx\n", (unsigned long long)data_off);
    printf("[X] Data Size: %016llx\n", (unsigned long long)data_size);
    printf("[X] ContentID: '%s'\n", cid);
    printf("[X] QA_Digest: %s\n", qa_str);
    if (licensee_dec) {
        printf("[X] K Licensee: ");
        for (int i = 0; i < 0x10; i++) printf("%02x", licensee_dec[i]);
        putchar('\n');
        free(licensee_dec);
    }
    putchar('\n');

    if (type != 0x00000001) {
        fprintf(stderr, "Unsupported Type\n");
        free(data);
        return;
    }

    if (item_count == 0) { free(data); return; }

    printf("Listing: \"%s\"\n", filename);
    puts("+) overwrite, -) no overwrite");
    putchar('\n');

    const uint8_t *data_enc = data + data_off;
    if (data_off + (uint64_t)PKG_FILE_HDR_SIZE * item_count > data_len) {
        fprintf(stderr, "PKG: data area truncated\n");
        free(data);
        return;
    }

    /* Decrypt file descriptors */
    uint8_t ctx2[64];
    key_to_context(qa_digest, ctx2);
    size_t desc_bytes = (size_t)PKG_FILE_HDR_SIZE * item_count;
    uint8_t *dec_descs = pkg_crypt(ctx2, data_enc, desc_bytes);
    if (!dec_descs) { free(data); return; }

    for (uint32_t i = 0; i < item_count; i++) {
        const uint8_t *fh = dec_descs + i * PKG_FILE_HDR_SIZE;
        uint32_t fn_off  = rd_be32(fh);
        uint32_t fn_len  = rd_be32(fh + 4);
        uint64_t fsize   = rd_be64(fh + 16);
        uint32_t flags   = rd_be32(fh + 24);

        /* Decrypt file name from encrypted data with continuing ctx */
        uint8_t *name_dec = pkg_crypt(ctx2, data_enc + fn_off, fn_len);
        char name[FH_MAX_NAME] = {0};
        if (name_dec) {
            size_t nlen = fn_len < FH_MAX_NAME - 1 ? fn_len : FH_MAX_NAME - 1;
            memcpy(name, name_dec, nlen);
            /* Null-terminate at first \0 */
            for (size_t k = 0; k < nlen; k++) {
                if (name[k] == '\0') { name[k] = '\0'; break; }
            }
            name[nlen] = '\0';
            free(name_dec);
        }

        char line[64];
        if ((flags & 0xFF) == TYPE_NPDRMSELF)
            strcpy(line, " NPDRM SELF:");
        else if ((flags & 0xFF) == TYPE_DIRECTORY)
            strcpy(line, "  directory:");
        else if ((flags & 0xFF) == TYPE_RAW)
            strcpy(line, "   raw data:");
        else
            strcpy(line, "    unknown:");

        printf("%s%c%11llu: %s\n",
               line,
               (flags & TYPE_OVERWRITE_ALLOWED) ? '+' : '-',
               (unsigned long long)fsize,
               name);
    }

    free(dec_descs);
    free(data);
}

/* ------------------------------------------------------------------ */
/* unpack (extract)                                                    */
/* ------------------------------------------------------------------ */
static void unpack_pkg(const char *filename)
{
    size_t data_len;
    uint8_t *data = read_file_alloc(filename, &data_len);
    if (!data) return;

    if (data_len < PKG_HDR_SIZE) {
        fprintf(stderr, "PKG: file too small\n");
        free(data);
        return;
    }

    uint32_t type        = rd_be32(data + 4);
    uint32_t item_count  = rd_be32(data + 20);
    uint64_t data_off    = rd_be64(data + 32);
    uint64_t data_size   = rd_be64(data + 40);
    const uint8_t *content_id = data + 48;
    const uint8_t *qa_digest  = data + 48 + 0x30;

    if (type != 0x00000001) {
        fprintf(stderr, "Unsupported Type\n");
        free(data);
        return;
    }
    if (item_count == 0) { free(data); return; }

    if (g_debug) {
        /* Print header (same as list_pkg header section) */
        uint32_t magic       = rd_be32(data);
        uint32_t type        = rd_be32(data + 4);
        uint32_t pkg_info_off = rd_be32(data + 8);
        uint32_t unk1        = rd_be32(data + 12);
        uint32_t head_size   = rd_be32(data + 16);
        uint32_t item_count  = rd_be32(data + 20);
        uint64_t package_size = rd_be64(data + 24);
        uint64_t data_off    = rd_be64(data + 32);
        uint64_t data_size   = rd_be64(data + 40);
        const uint8_t *content_id = data + 48;          /* 0x30 bytes */

        printf("[X] Magic: %08x\n", magic);
        printf("[X] Type: %08x\n", type);
        printf("[X] Offset to package info: %08x\n", pkg_info_off);
        printf("[ ] unk1: %08x\n", unk1);
        printf("[X] Head Size: %08x\n", head_size);
        printf("[X] Item Count: %08x\n", item_count);
        printf("[X] Package Size: %016llx\n", (unsigned long long)package_size);
        printf("[X] Data Offset: %016llx\n", (unsigned long long)data_off);
        printf("[X] Data Size: %016llx\n", (unsigned long long)data_size);
        printf("[X] ContentID: '%.48s'\n\n", content_id);
    }

    /* Create output directory from content ID */
    char dir[0x31] = {0};
    memcpy(dir, content_id, 0x30);
    make_dirs(dir);

    const uint8_t *data_enc = data + data_off;
    size_t enc_len = (size_t)data_size;
    if (data_off + data_size > data_len) enc_len = data_len - (size_t)data_off;

    /* Decrypt all data */
    uint8_t ctx[64];
    key_to_context(qa_digest, ctx);
    uint8_t *dec_data = pkg_crypt(ctx, data_enc, enc_len);
    if (!dec_data) { free(data); return; }

    /* Parse file descriptors */
    for (uint32_t i = 0; i < item_count; i++) {
        const uint8_t *fh = dec_data + i * PKG_FILE_HDR_SIZE;
        uint32_t fn_off  = rd_be32(fh);
        uint32_t fn_len  = rd_be32(fh + 4);
        uint64_t foff    = rd_be64(fh + 8);
        uint64_t fsize   = rd_be64(fh + 16);
        uint32_t flags   = rd_be32(fh + 24);

        /* Extract file name from decrypted data */
        char name[FH_MAX_NAME] = {0};
        if (fn_off + fn_len <= enc_len) {
            size_t nlen = fn_len < FH_MAX_NAME - 1 ? fn_len : FH_MAX_NAME - 1;
            memcpy(name, dec_data + fn_off, nlen);
            name[nlen] = '\0';
        }

        char outpath[600];
        snprintf(outpath, sizeof(outpath), "%s/%s", dir, name);

        if ((flags & 0xFF) == TYPE_DIRECTORY) {
            make_dirs(outpath);
        } else {
            /* Ensure parent directories exist */
            char parent[600];
            strncpy(parent, outpath, sizeof(parent) - 1);
            char *last_sep = strrchr(parent, '/');
            if (last_sep) { *last_sep = '\0'; make_dirs(parent); }

            FILE *fp = fopen(outpath, "wb");
            if (!fp) {
                perror(outpath);
            } else {
                if (foff + fsize <= enc_len)
                    fwrite(dec_data + foff, 1, (size_t)fsize, fp);
                fclose(fp);
            }
        }

        if (g_debug) {
            printf("[X] File Name: %s [%s]%s Overwrite %s\n",
                   name,
                   (flags & 0xFF) == TYPE_NPDRMSELF ? "NPDRM Self" :
                   (flags & 0xFF) == TYPE_DIRECTORY  ? "Directory"  :
                   (flags & 0xFF) == TYPE_RAW         ? "Raw Data"   : "Unknown",
                   (flags & TYPE_OVERWRITE_ALLOWED) ? " " : " NOT",
                   (flags & TYPE_OVERWRITE_ALLOWED) ? "allowed." : "allowed.");

            printf("[X] File Name offset: %08x\n", fn_off);
            printf("[X] File Name Length: %08x\n", fn_len);
            printf("[X] Offset To File Data: %016llx\n", (unsigned long long)foff);
            printf("[X] File Size: %016llx\n", (unsigned long long)fsize);
            printf("[X] Flags: %08x\n\n", flags);
        }
    }

    free(dec_data);
    free(data);
}

/* ------------------------------------------------------------------ */
/* pack                                                                */
/* ------------------------------------------------------------------ */

/* SELF magic: first 9 bytes of a fake-SELF file */
static const uint8_t SELF_MAGIC[9] = {
    0x53, 0x43, 0x45, 0x00,   /* "SCE\0" */
    0x00, 0x00, 0x00, 0x02,   /* headerVer = 2 BE */
    0x80                       /* first byte of flags = 0x8000 BE */
};

/* Files are read, encrypted and written this much at a time. Must be a
 * multiple of 0x10. */
#define IO_BLOCK_SIZE (256 * 1024)

/* Writes the encrypted data area */
typedef struct {
    FILE    *fp;
    uint8_t  ctx[64];
    size_t   used;
    uint8_t  buf[IO_BLOCK_SIZE];
} pkg_writer_t;

static int writer_flush(pkg_writer_t *w)
{
    pkg_crypt_to(w->ctx, w->buf, w->buf, w->used);
    size_t n = fwrite(w->buf, 1, w->used, w->fp);
    int ok = n == w->used;
    w->used = 0;
    return ok ? 0 : -1;
}

/* data NULL writes zeros */
static int writer_put(pkg_writer_t *w, const uint8_t *data, size_t len)
{
    while (len > 0) {
        size_t n = IO_BLOCK_SIZE - w->used;
        if (n > len) n = len;
        if (data) { memcpy(w->buf + w->used, data, n); data += n; }
        else memset(w->buf + w->used, 0, n);
        w->used += n;
        len -= n;
        if (w->used == IO_BLOCK_SIZE && writer_flush(w)) return -1;
    }
    return 0;
}

static uint8_t g_io_buf[IO_BLOCK_SIZE];

/* Read len bytes at off, within a file of size bytes. Returns 1 if it could. */
static int read_at(FILE *fp, uint64_t size, uint64_t off, uint8_t *buf, size_t len)
{
    if (off > size || len > size - off) return 0;
    return FSEEK64(fp, off) == 0 && fread(buf, 1, len, fp) == len;
}

/* If the file is an NPDRM SELF, get where its EbootMeta goes. Returns 0 if
 * no error, for other files too. */
static int find_npd(FILE *fp, pkg_file_entry_t *e)
{
    uint8_t hdr[SELF_HDR_SIZE], app[SELF_APPINFO_SIZE], dig[PKG_DIGEST_SIZE];

    if (!read_at(fp, e->data_size, 0, hdr, sizeof(hdr)) ||
        memcmp(hdr, SELF_MAGIC, sizeof(SELF_MAGIC)) != 0)
        return 0;

    if (!read_at(fp, e->data_size, rd_be64(hdr + 40), app, sizeof(app)) ||
        rd_be32(app + 12) != 8)
        return 0;

    /* Walk digest blocks to find type 3 */
    uint64_t off = rd_be64(hdr + 88);
    while (read_at(fp, e->data_size, off, dig, sizeof(dig))) {
        uint32_t size = rd_be32(dig + 4);
        if (rd_be32(dig) == 3) {
            off += PKG_DIGEST_SIZE; /* past the digest block header */
            if (e->data_size - off < EBOOT_META_SIZE) {
                fprintf(stderr, "Truncated SELF: %s\n", e->src_path);
                return -1;
            }
            e->npd_off = off;
            return 0;
        }
        if (rd_be64(dig + 8) != 1 || size == 0) break;
        off += size;
    }
    return 0;
}

/* First pass over a file: add it to the QA digest, and see if it is an NPDRM
 * SELF, which needs a digest of its own. Returns 0 if no error. */
static int hash_file(pkg_file_entry_t *e, SHA1Context *qa_ctx)
{
    FILE *fp = fopen(e->src_path, "rb");
    if (!fp) { perror(e->src_path); return -1; }

    SHA1Context ctx;
    SHA1Reset(&ctx);

    uint64_t total = 0;
    size_t n;
    int ret = find_npd(fp, e);
    clearerr(fp);
    if (ret == 0 && FSEEK64(fp, 0) != 0) ret = -1;
    while (ret == 0 && (n = fread(g_io_buf, 1, IO_BLOCK_SIZE, fp)) > 0) {
        SHA1Input(qa_ctx, g_io_buf, (unsigned)n);
        if (e->npd_off) SHA1Input(&ctx, g_io_buf, (unsigned)n);
        total += n;
    }
    if (ret == 0 && (ferror(fp) || total != e->data_size)) {
        fprintf(stderr, "Cannot read: %s\n", e->src_path);
        ret = -1;
    }
    fclose(fp);

    SHA1Result(&ctx);
    SHA1Finalize(&ctx, e->sha1);
    return ret;
}

/* Copy len bytes from a file to the package. Returns 0 if no error. */
static int copy_data(pkg_writer_t *w, FILE *fp, const char *path, uint64_t len)
{
    while (len > 0) {
        size_t n = len > IO_BLOCK_SIZE ? IO_BLOCK_SIZE : (size_t)len;
        if (fread(g_io_buf, 1, n, fp) != n) {
            fprintf(stderr, "Cannot read, or changed while packing: %s\n", path);
            return -1;
        }
        if (writer_put(w, g_io_buf, n)) return -1;
        len -= n;
    }
    return 0;
}

/* Second pass: write a file to the package. Returns 0 if no error. */
static int write_file(pkg_writer_t *w, const pkg_file_entry_t *e, const char *contentid)
{
    FILE *fp = fopen(e->src_path, "rb");
    if (!fp) { perror(e->src_path); return -1; }

    int ret;
    if (e->npd_off) {
        /* Build EbootMeta (0x80 bytes) */
        uint8_t meta[EBOOT_META_SIZE];
        memset(meta, 0, EBOOT_META_SIZE);
        wr_be32(meta,     0x4E504400U); /* magic "NPD\0" */
        wr_be32(meta + 4, 1);           /* unk1 */
        wr_be32(meta + 8, 3);           /* drmType = 3 (Free) */
        wr_be32(meta + 12, 1);          /* unk2 */
        /* contentID */
        size_t cid_len = strlen(contentid);
        if (cid_len > 0x30) cid_len = 0x30;
        memcpy(meta + 16, contentid, cid_len);
        /* fileSHA1, notSHA1, notXORKLSHA1 */
        for (int j = 0; j < 0x10; j++) {
            meta[0x40 + j] = e->sha1[j];
            meta[0x50 + j] = (~e->sha1[j]) & 0xff;
            meta[0x60 + j] = (j == 0x0f ? 1 : 0) ^ meta[0x50 + j] ^ 0xaa;
        }

        /* It replaces the 0x80 bytes at npd_off */
        ret = copy_data(w, fp, e->src_path, e->npd_off);
        if (!ret) ret = writer_put(w, meta, EBOOT_META_SIZE);
        if (!ret) ret = FSEEK64(fp, e->npd_off + EBOOT_META_SIZE);
        if (!ret) ret = copy_data(w, fp, e->src_path,
                                  e->data_size - e->npd_off - EBOOT_META_SIZE);
    } else {
        ret = copy_data(w, fp, e->src_path, e->data_size);
    }
    fclose(fp);

    /* Pad to 0x10-aligned file_size */
    if (!ret) ret = writer_put(w, NULL,
                               (size_t)(((e->file_size + 0x0fULL) & ~0x0fULL) - e->data_size));
    return ret;
}

/* Don't leave a broken package behind; a device such as /dev/null stays */
static void remove_output(const char *path)
{
#ifndef _WIN32
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return;
#endif
    remove(path);
}

/* Returns 0 if no error */
static int pack_pkg(const char *folder, const char *contentid,
                    const char *outname)
{
    /* -------------------------------------------------------------- */
    /* Gather files                                                     */
    /* -------------------------------------------------------------- */
    if (get_files(folder, strlen(folder))) return -1;

    int item_count = g_file_count;

    /* -------------------------------------------------------------- */
    /* Lay out the data area: file descriptors, file names, file data   */
    /* -------------------------------------------------------------- */

    /* Step 1: assign fileNameOff values.
     * File name area starts at 0x20 * item_count. */
    uint64_t data_size = (uint64_t)PKG_FILE_HDR_SIZE * item_count;

    for (int i = 0; i < item_count; i++) {
        g_files[i].file_name_off = (uint32_t)data_size;
        data_size += (g_files[i].filename_len + 0x0f) & ~0x0fu;
    }

    size_t file_desc_length = (size_t)data_size; /* size of header area */

    /* Step 2: assign fileOff values (after all names). */
    for (int i = 0; i < item_count; i++) {
        g_files[i].file_off = data_size;
        data_size += (g_files[i].file_size + 0x0fULL) & ~0x0fULL;
    }

    /* Step 3: file descriptors and names (0x10-aligned each) */
    uint8_t *file_desc = (uint8_t *)xrealloc(NULL, file_desc_length);
    memset(file_desc, 0, file_desc_length);
    for (int i = 0; i < item_count; i++) {
        write_file_hdr(file_desc + (size_t)PKG_FILE_HDR_SIZE * i, &g_files[i]);
        memcpy(file_desc + g_files[i].file_name_off, g_files[i].filename,
               g_files[i].filename_len);
    }

    /* -------------------------------------------------------------- */
    /* Build PKG header                                                 */
    /* -------------------------------------------------------------- */
    uint8_t hdr[PKG_HDR_SIZE];
    memset(hdr, 0, PKG_HDR_SIZE);
    wr_be32(hdr,      PKG_MAGIC);
    wr_be32(hdr + 4,  0x01);
    wr_be32(hdr + 8,  0xC0);   /* pkgInfoOff */
    wr_be32(hdr + 12, 0x05);   /* unk1 */
    wr_be32(hdr + 16, 0x80);   /* headSize */
    wr_be32(hdr + 20, (uint32_t)item_count);
    wr_be64(hdr + 24, data_size + 0x1A0); /* packageSize */
    wr_be64(hdr + 32, 0x140);  /* dataOff */
    wr_be64(hdr + 40, data_size); /* dataSize */
    /* contentID */
    size_t cid_len = strlen(contentid);
    if (cid_len > 0x30) cid_len = 0x30;
    memcpy(hdr + 48, contentid, cid_len);
    /* QADigest and KLicensee are zero for now */

    /* QA digest = SHA1(all original file data || header || file descriptor area) */
    SHA1Context qa_ctx;
    SHA1Reset(&qa_ctx);

    for (int i = 0; i < item_count; i++) {
        if (g_files[i].src_path && hash_file(&g_files[i], &qa_ctx)) {
            free(file_desc);
            return -1;
        }
    }

    //SHA1Input(&qa_ctx, hdr, PKG_HDR_SIZE);
    /* to match pkg.py behavior, uses zeroed contentID */
    SHA1Input(&qa_ctx, hdr, 0x30);
    SHA1Input(&qa_ctx, hdr + 0x60, 0x20);
    SHA1Input(&qa_ctx, hdr + 0x60, 0x20);
    SHA1Input(&qa_ctx, hdr + 0x60, 0x10);

    SHA1Input(&qa_ctx, file_desc, (unsigned)file_desc_length);
    SHA1Result(&qa_ctx);
    uint8_t qa_digest[20];
    SHA1Finalize(&qa_ctx, qa_digest);

    /* Store first 16 bytes of QA digest in header */
    memcpy(hdr + 48 + 0x30, qa_digest, 0x10);

    /* KLicensee: encrypt 16 zero bytes with QADigest key, counter=0xFFFFFFFFFFFFFFFF */
    uint8_t klic_ctx[64];
    key_to_context(hdr + 48 + 0x30, klic_ctx);
    set_context_num(klic_ctx, 0xFFFFFFFFFFFFFFFFULL);
    uint8_t zero16[16] = {0};
    pkg_crypt_to(klic_ctx, hdr + 48 + 0x40, zero16, 0x10);

    /* -------------------------------------------------------------- */
    /* Build MetaHeader (0x40 bytes, big-endian)                       */
    /* -------------------------------------------------------------- */
    uint8_t meta_hdr[PKG_META_SIZE];
    memset(meta_hdr, 0, PKG_META_SIZE);
    wr_be32(meta_hdr,       1);     /* unk1 */
    wr_be32(meta_hdr + 4,   4);     /* unk2 */
    wr_be32(meta_hdr + 8,   3);     /* drmType = 3 (Free) */
    wr_be32(meta_hdr + 12,  2);     /* unk4 */
    wr_be32(meta_hdr + 16,  4);     /* unk21 */
    wr_be32(meta_hdr + 20,  5);     /* unk22 (5 = gameexec) */
    wr_be32(meta_hdr + 24,  3);     /* unk23 */
    wr_be32(meta_hdr + 28,  4);     /* unk24 */
    wr_be32(meta_hdr + 32,  0x0e);  /* unk31 (0xE = normal) */
    wr_be32(meta_hdr + 36,  4);     /* unk32 */
    wr_be32(meta_hdr + 40,  8);     /* unk33 */
    wr_be64(meta_hdr + 44,  data_size); /* dataSize */
    wr_be32(meta_hdr + 52,  5);     /* unk42 */
    wr_be32(meta_hdr + 56,  4);     /* unk43 */
    wr_be16(meta_hdr + 60,  0x1061); /* packagedBy */
    wr_be16(meta_hdr + 62,  0);     /* packageVersion */

    /* -------------------------------------------------------------- */
    /* Open output file                                                 */
    /* -------------------------------------------------------------- */
    char default_name[256];
    if (!outname) {
        snprintf(default_name, sizeof(default_name), "%s.pkg", contentid);
        outname = default_name;
    }
    FILE *out = fopen(outname, "wb");
    if (!out) { perror(outname); free(file_desc); return -1; }

    /* Write header (0x80 bytes) */
    fwrite(hdr, 1, PKG_HDR_SIZE, out);

    /* Header SHA1[3:19] = 16 bytes */
    uint8_t hdr_sha[20];
    sha1_hash(hdr, PKG_HDR_SIZE, hdr_sha);
    fwrite(hdr_sha + 3, 1, 16, out);

    /* MetaBlock SHA1[3:19] + padding + various encrypted pads */
    uint8_t meta_sha[20];
    sha1_hash(meta_hdr, PKG_META_SIZE, meta_sha);
    const uint8_t *metasha16 = meta_sha + 3;

    /* metaBlockSHAPad = 0x30 zero bytes */
    uint8_t meta_sha_pad[0x30];
    memset(meta_sha_pad, 0, 0x30);

    /* Encrypt metaBlockSHAPad with metaSHA key */
    uint8_t ms_ctx[64];
    key_to_context(metasha16, ms_ctx);
    uint8_t enc1[0x30];
    pkg_crypt_to(ms_ctx, enc1, meta_sha_pad, 0x30);

    /* Encrypt enc1 with headerSHA key */
    uint8_t hs_ctx[64];
    key_to_context(hdr_sha + 3, hs_ctx);
    uint8_t enc2[0x30];
    pkg_crypt_to(hs_ctx, enc2, enc1, 0x30);

    fwrite(enc2, 1, 0x30, out);
    fwrite(meta_hdr, 1, PKG_META_SIZE, out);
    fwrite(metasha16, 1, 16, out);
    fwrite(enc1, 1, 0x30, out);

    /* Encrypt and write data */
    static pkg_writer_t w;
    w.fp = out;
    key_to_context(hdr + 48 + 0x30, w.ctx);
    int ret = writer_put(&w, file_desc, file_desc_length);
    for (int i = 0; ret == 0 && i < item_count; i++)
        if (g_files[i].src_path) ret = write_file(&w, &g_files[i], contentid);
    if (ret == 0) ret = writer_flush(&w);
    free(file_desc);

    /* 0x60 trailing zero bytes */
    uint8_t trail[0x60];
    memset(trail, 0, 0x60);
    fwrite(trail, 1, 0x60, out);

    int write_error = ferror(out);
    if (fclose(out) != 0) write_error = 1;
    if (ret || write_error) {
        if (write_error) fprintf(stderr, "Cannot write: %s\n", outname);
        remove_output(outname);
        return -1;
    }

    /* Print header (same as Python's print(header)) */
    {
        uint8_t lic_ctx2[64];
        key_to_context(hdr + 48 + 0x30, lic_ctx2);
        set_context_num(lic_ctx2, 0xFFFFFFFFFFFFFFFFULL);
        uint8_t *lic2 = pkg_crypt(lic_ctx2, hdr + 48 + 0x40, 0x10);

        char cid_str[0x31] = {0};
        memcpy(cid_str, hdr + 48, 0x30);
        char qa_str[33] = {0};
        for (int i = 0; i < 0x10; i++) {
            if (hdr[48 + 0x30 + i] == 0) break;
            char tmp[4];
            snprintf(tmp, sizeof(tmp), "%X", hdr[48 + 0x30 + i]);
            strcat(qa_str, tmp);
        }

        printf("[X] Magic: %08x\n", PKG_MAGIC);
        printf("[X] Type: %08x\n", 0x01);
        printf("[X] Offset to package info: %08x\n", 0xC0);
        printf("[ ] unk1: %08x\n", 0x05);
        printf("[X] Head Size: %08x\n", 0x80);
        printf("[X] Item Count: %08x\n", (uint32_t)item_count);
        printf("[X] Package Size: %016llx\n",
               (unsigned long long)(data_size + 0x1A0));
        printf("[X] Data Offset: %016llx\n", (unsigned long long)0x140ULL);
        printf("[X] Data Size: %016llx\n", (unsigned long long)data_size);
        printf("[X] ContentID: '%s'\n", cid_str);
        printf("[X] QA_Digest: %s\n", qa_str);
        if (lic2) {
            printf("[X] K Licensee: ");
            for (int i = 0; i < 0x10; i++) printf("%02x", lic2[i]);
            putchar('\n');
            free(lic2);
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Usage / version                                                     */
/* ------------------------------------------------------------------ */
static void usage(void)
{
    puts("pkg v" PS3PKG_APP_VERSION " - PS3 PKG file utility\n");
    puts("usage:\n"
         "\n"
         "    pkg --contentid=<content-id> target-directory [out-file]\n"
         "\n"
         "    pkg [options] npdrm-package\n"
         "        -l | --list             list packaged files.\n"
         "        -x | --extract          extract package.\n"
         "        -d | --debug            print debug info.\n"
         "\n"
         "    pkg [options]\n"
         "        -c | --contentid        content ID for packing.\n"
         "        -v | --version          print revision.\n"
         "        -h | --help             print this message.");
}

static void version(void)
{
    puts("pkg " PS3PKG_APP_VERSION);
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
int main(int argc, char *argv[])
{
    int do_extract   = 0;
    int do_list      = 0;
    char *extract_file = NULL;
    char *list_file    = NULL;
    char *contentid    = NULL;

    static struct option long_opts[] = {
        {"help",      no_argument,       NULL, 'h'},
        {"extract",   required_argument, NULL, 'x'},
        {"debug",     no_argument,       NULL, 'd'},
        {"version",   no_argument,       NULL, 'v'},
        {"list",      required_argument, NULL, 'l'},
        {"contentid", required_argument, NULL, 'c'},
        {NULL, 0, NULL, 0}
    };

    int opt;
    while ((opt = getopt_long(argc, argv, "hx:dvl:c:", long_opts, NULL)) != -1) {
        switch (opt) {
        case 'h': usage();   return 0;
        case 'v': version(); return 0;
        case 'x': extract_file = optarg; do_extract = 1; break;
        case 'l': list_file    = optarg; do_list    = 1; break;
        case 'd': g_debug = 1; break;
        case 'c': contentid = optarg; break;
        default:  usage(); return 2;
        }
    }

    if (do_extract) {
        unpack_pkg(extract_file);
    } else if (do_list) {
        list_pkg(list_file);
    } else {
        /* Pack mode: need contentid and 1 or 2 positional args */
        int remaining = argc - optind;
        if (remaining == 1 && contentid) {
            return pack_pkg(argv[optind], contentid, NULL) ? 1 : 0;
        } else if (remaining == 2 && contentid) {
            return pack_pkg(argv[optind], contentid, argv[optind + 1]) ? 1 : 0;
        } else {
            usage();
            return 2;
        }
    }

    return 0;
}
