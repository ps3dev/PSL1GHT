/*
 * prxgen - build a loadable CellOS Lv-2 relocatable module (PRX) from a
 * -Wl,-q linked PPU ELF, validate it, and read its export table.
 *
 * A C port of PS3DK's tools/prx-gen (MIT, https://github.com/FirebirdTA01/PS3DK)
 * adapted to PSL1GHT's 24-byte ELFv1 function descriptors:
 *   - every .opd entry gets its third doubleword filled with the 32-bit
 *     {code, toc} pair the loader and import trampolines read (what sprxlinker
 *     does for executables), plus two relocations so it survives loading;
 *   - R_PPC64_TOC (the TOC doubleword of a descriptor) always resolves to .TOC.;
 *   - `check' simulates loading at independent segment bases and verifies that
 *     every export and every descriptor resolves to code and to the module TOC.
 */

#ifndef PRXGEN_H
#define PRXGEN_H

#include <stddef.h>
#include <stdint.h>

#define PRXGEN_VERSION "1.0.0"

/* ---- ELF constants ------------------------------------------------------ */

#define EHDR_SIZE 64
#define PHDR_SIZE 56
#define SHDR_SIZE 64
#define SYM_SIZE  24
#define RELA_SIZE 24

#define ET_EXEC           2
#define ET_SCE_PPURELEXEC 0xFFA4
#define ELFOSABI_LV2      0x66
#define EM_PPC64          21

#define PT_LOAD           1
#define PT_SCE_PPURELA    0x700000A4u

#define PF_X     0x1u
#define PF_W     0x2u
#define PF_R     0x4u
#define PF_SPU_W 0x00200000u
#define PF_SPU_R 0x00400000u

#define SHT_PROGBITS 1
#define SHT_SYMTAB   2
#define SHT_RELA     4
#define SHT_NOBITS   8
#define SHF_ALLOC    0x2u

#define SHN_UNDEF  0
#define SHN_ABS    0xFFF1
#define SHN_COMMON 0xFFF2

/* ---- module format ------------------------------------------------------ */

#define MODULE_INFO_SECTION ".rodata.sceModuleInfo"
#define MODULE_INFO_SYMBOL  "__sys_prx_module_info"
#define MODULE_INFO_SIZE    52
#define MI_ATTRIBUTES    0x00
#define MI_VERSION       0x02 /* minor, then major */
#define MI_NAME          0x04
#define MI_NAME_LEN      28
#define MI_TOC           0x20
#define MI_EXPORTS_START 0x24
#define MI_EXPORTS_END   0x28
#define MI_IMPORTS_START 0x2C
#define MI_IMPORTS_END   0x30

#define LIB_RECORD_SIZE    44   /* stride when a record's size byte is 0 */
#define EXPORT_RECORD_SIZE 0x1c
#define IMPORT_RECORD_SIZE 0x2c
#define LR_SIZE       0x00
#define LR_VERSION    0x02
#define LR_ATTRIBUTES 0x04
#define LR_NUM_FUNC   0x06
#define LR_NUM_VAR    0x08
#define LR_NUM_TLSVAR 0x0A
#define LR_NAME       0x10
#define LR_NIDS       0x14
#define LR_ADDRS      0x18

#define LIB_ATTR_LIBRARY    0x0001
#define LIB_ATTR_MANAGEMENT 0x8000

#define NID_MODULE_START 0xBC9A0086u

#define PRX_RELOC_SIZE       24
#define INDEX_VALUE_ABSOLUTE 0xFF

/* Offset of the 32-bit {code, toc} pair inside a 24-byte descriptor. */
#define OPD_ENTRY_SIZE   24
#define OPD_COMPACT_OFF  16

/* ---- parsed ELF --------------------------------------------------------- */

typedef struct {
	uint32_t p_type, p_flags;
	uint64_t p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align;
} Phdr;

typedef struct {
	const char *name;
	uint32_t sh_type;
	uint64_t sh_flags, sh_addr, sh_offset, sh_size;
	uint32_t sh_link, sh_info;
} Shdr;

typedef struct {
	const char *name;
	uint8_t st_bind;	/* STB_LOCAL 0, STB_GLOBAL 1, STB_WEAK 2 */
	uint16_t st_shndx;
	uint64_t st_value;
} Sym;

typedef struct {
	uint32_t target;   /* section the relocation patches (sh_info) */
	uint64_t r_offset;
	uint32_t r_sym, r_type;
	int64_t  r_addend;
} Rela;

typedef struct {
	uint8_t *data;
	size_t size;
	uint16_t e_type;
	uint64_t e_phoff;
	uint16_t e_phnum, e_shnum;
	Phdr *phdrs;
	Shdr *shdrs;
	Sym *syms;
	size_t nsyms;
	/* PT_LOAD segments only, in program-header order: the loader's
	   index_addr / index_value count these. */
	Phdr *loads;
	size_t nloads;
} Elf;

/* One relocation-segment record. */
typedef struct {
	uint64_t offset;
	uint8_t index_value, index_addr;
	uint32_t type;
	uint64_t ptr;
} PrxReloc;

typedef struct {
	PrxReloc *v;
	size_t n, cap;
} RelocList;

typedef struct {
	char name[MI_NAME_LEN];
	uint8_t major, minor;
	uint16_t attributes;
} Identity;

typedef struct {
	uint64_t vaddr;
	uint8_t size;
	uint16_t version, attributes, num_func, num_var, num_tlsvar;
	uint32_t name_ptr, nids_ptr, addrs_ptr;
} LibRecord;

/* ---- util.c ------------------------------------------------------------- */

extern const char *prxgen_prog;
void die(const char *fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));
void warnx(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void *xmalloc(size_t n);
void *xrealloc(void *p, size_t n);
uint8_t *read_file(const char *path, size_t *size);
void write_file(const char *path, const uint8_t *data, size_t size);

uint16_t rd16(const uint8_t *b);
uint32_t rd32(const uint8_t *b);
uint64_t rd64(const uint8_t *b);
void wr16(uint8_t *b, uint16_t v);
void wr32(uint8_t *b, uint32_t v);
void wr64(uint8_t *b, uint64_t v);

/* ---- elf.c -------------------------------------------------------------- */

void elf_parse(Elf *elf, uint8_t *data, size_t size, const char *path);
void elf_free(Elf *elf);
const Shdr *elf_section(const Elf *elf, const char *name);
const Sym *elf_symbol(const Elf *elf, const char *name);
int phdr_contains(const Phdr *p, uint64_t addr);
int load_index_of_vaddr(const Elf *elf, uint64_t addr);       /* -1 if none */
int64_t file_offset_of_vaddr(const Elf *elf, uint64_t addr);  /* backed by file; -1 if none */
int64_t mem_offset_of_vaddr(const Elf *elf, uint64_t addr);   /* inside memsz; -1 if none */
Rela *elf_allocated_relas(const Elf *elf, size_t *count);
int elf_has_merged_rela(const Elf *elf);
const char *cstr_at(const Elf *elf, int64_t off);

/* ---- module.c ----------------------------------------------------------- */

typedef struct { uint64_t vaddr, file_offset; } ModuleInfoLoc;

ModuleInfoLoc locate_module_info(const Elf *elf);
int read_identity(const Elf *elf, Identity *out);   /* 0 if not declared */
void resolve_identity(const Identity *declared, const char *name, const int *version,
		      const int *attributes, Identity *out);
void write_identity(uint8_t *data, size_t size, const ModuleInfoLoc *loc, const Identity *id);
size_t walk_records(const Elf *elf, uint64_t start, uint64_t end, LibRecord **out);
const char *record_name(const Elf *elf, uint32_t ptr);
int fixup_import_counts(const Elf *elf, uint8_t *data);

/* ---- reloc.c ------------------------------------------------------------ */

typedef struct {
	RelocList relocs;
	size_t dropped;
	size_t opd_entries;     /* descriptors filled and relocated */
	size_t toc_fixed;       /* R_PPC64_TOC words resolved to .TOC. */
	char **warnings;
	size_t nwarnings;
} Conversion;

void convert_relocs(const Elf *elf, uint8_t *out, Conversion *conv, int skip_descriptors);
void reloc_write(const PrxReloc *r, uint8_t *b);
void reloc_read(const uint8_t *b, PrxReloc *r);

/* ---- commands ----------------------------------------------------------- */

typedef struct {
	const char *input, *output, *name;
	int have_version, version_major, version_minor;
	int have_attributes, attributes;
	int allow_unrelocated_module_info;
	int quiet;
	int test_skip_descriptors; /* tests only: leave .opd words as upstream prx-gen does */
} BuildOptions;

int cmd_build(const BuildOptions *opts);
int cmd_check(const char *input);
int cmd_exports(const char *input, const char *output, const char *library, int yaml, const char *config);

/* ---- nid.c --------------------------------------------------------------- */

uint32_t nid_of(const char *name);
int cmd_nid(int argc, char **argv);
int cmd_nids(const char *input, const char *output);

#endif
