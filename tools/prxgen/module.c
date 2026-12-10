/* module.c - module info block, SYS_MODULE_INFO identity and library records. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prxgen.h"

/* Non-loaded section SYS_MODULE_INFO (<sys/moduleexport.h>) fills:
   "PMI\1", u16 attributes, u8 major, u8 minor, char name[28]. */
#define IDENTITY_SECTION        ".psl1ght.module_identity"
#define IDENTITY_SECTION_PS3DK  ".ps3dk.module_identity"
#define IDENTITY_SIZE           36

ModuleInfoLoc locate_module_info(const Elf *elf)
{
	ModuleInfoLoc loc;
	const Shdr *sh = elf_section(elf, MODULE_INFO_SECTION);
	const Sym *sym;
	int seg;

	if (sh) {
		if (sh->sh_size < MODULE_INFO_SIZE)
			die("%s is only %llu bytes; the module info block is %d", MODULE_INFO_SECTION,
			    (unsigned long long)sh->sh_size, MODULE_INFO_SIZE);
		loc.vaddr = sh->sh_addr;
		loc.file_offset = sh->sh_offset;
		return loc;
	}
	sym = elf_symbol(elf, MODULE_INFO_SYMBOL);
	if (!sym)
		die("neither section %s nor symbol %s found; link against the PRX crt (lv2-prx-crt.o), "
		    "which defines the module info block", MODULE_INFO_SECTION, MODULE_INFO_SYMBOL);
	seg = load_index_of_vaddr(elf, sym->st_value);
	if (seg < 0) die("module info symbol is not inside any PT_LOAD segment");
	loc.vaddr = sym->st_value;
	loc.file_offset = elf->loads[seg].p_offset + (sym->st_value - elf->loads[seg].p_vaddr);
	return loc;
}

int read_identity(const Elf *elf, Identity *out)
{
	const Shdr *sh = NULL;
	const uint8_t *rec;
	const char *names[2] = { IDENTITY_SECTION, IDENTITY_SECTION_PS3DK };
	size_t i, j, len;
	int found = 0;

	for (i = 0; i < elf->e_shnum; i++)
		for (j = 0; j < 2; j++)
			if (!strcmp(elf->shdrs[i].name, names[j])) {
				sh = &elf->shdrs[i];
				found++;
			}
	if (!found) return 0;
	if (found > 1) die("more than one module identity section: SYS_MODULE_INFO must appear exactly once per module");
	if (sh->sh_type != SHT_PROGBITS || (sh->sh_flags & SHF_ALLOC))
		die("%s must be a PROGBITS section that is not loaded (type %u, flags 0x%llx)", sh->name,
		    sh->sh_type, (unsigned long long)sh->sh_flags);
	if (sh->sh_size != IDENTITY_SIZE)
		die("%s is %llu bytes, expected %d: SYS_MODULE_INFO must appear exactly once per module",
		    sh->name, (unsigned long long)sh->sh_size, IDENTITY_SIZE);
	if (sh->sh_offset > elf->size || elf->size - sh->sh_offset < IDENTITY_SIZE)
		die("%s runs past the end of the file", sh->name);
	rec = elf->data + sh->sh_offset;
	if (memcmp(rec, "PMI", 3) != 0) die("%s does not start with the expected magic", sh->name);

	for (len = 0; len < MI_NAME_LEN && rec[8 + len]; len++)
		;
	if (len == MI_NAME_LEN) die("%s: module name is not NUL-terminated", sh->name);
	if (len == 0) die("%s: module name is empty", sh->name);
	for (j = len; j < MI_NAME_LEN; j++)
		if (rec[8 + j]) die("%s: bytes after the module name's NUL are not zero", sh->name);

	memset(out, 0, sizeof(*out));
	memcpy(out->name, rec + 8, len);
	out->attributes = rd16(rec + 4);
	out->major = rec[6];
	out->minor = rec[7];
	return 1;
}

void resolve_identity(const Identity *declared, const char *name, const int *version,
		      const int *attributes, Identity *out)
{
	memset(out, 0, sizeof(*out));

	if (declared && name && strcmp(declared->name, name) != 0)
		die("module name mismatch: SYS_MODULE_INFO declares '%s' but --name is '%s'", declared->name, name);
	if (declared) {
		strcpy(out->name, declared->name);
	} else if (name) {
		if (strlen(name) >= MI_NAME_LEN)
			die("module name '%s' is %zu bytes; the field holds %d including its NUL", name, strlen(name), MI_NAME_LEN);
		if (!*name) die("module name is empty");
		strcpy(out->name, name);
	} else {
		die("no module name: pass --name or declare SYS_MODULE_INFO in the module source");
	}

	if (declared && version && (declared->major != version[0] || declared->minor != version[1]))
		die("module version mismatch: SYS_MODULE_INFO declares %u.%u but --version is %d.%d",
		    declared->major, declared->minor, version[0], version[1]);
	if (declared) {
		out->major = declared->major;
		out->minor = declared->minor;
	} else if (version) {
		out->major = (uint8_t)version[0];
		out->minor = (uint8_t)version[1];
	} else {
		out->major = 1;
		out->minor = 0;
	}

	if (declared && attributes && declared->attributes != *attributes)
		die("module attributes mismatch: SYS_MODULE_INFO declares 0x%04x but --attributes is 0x%04x",
		    declared->attributes, *attributes);
	out->attributes = declared ? declared->attributes : attributes ? (uint16_t)*attributes : 0;
}

void write_identity(uint8_t *data, size_t size, const ModuleInfoLoc *loc, const Identity *id)
{
	uint8_t *mi;
	if (loc->file_offset > size || size - loc->file_offset < MODULE_INFO_SIZE)
		die("module info block runs past the end of the file");
	mi = data + loc->file_offset;
	wr16(mi + MI_ATTRIBUTES, id->attributes);
	mi[MI_VERSION] = id->minor;
	mi[MI_VERSION + 1] = id->major;
	memset(mi + MI_NAME, 0, MI_NAME_LEN);
	memcpy(mi + MI_NAME, id->name, strlen(id->name));
}

size_t walk_records(const Elf *elf, uint64_t start, uint64_t end, LibRecord **out)
{
	LibRecord *v = NULL;
	size_t n = 0;
	uint64_t addr = start;

	while (addr < end) {
		int64_t off = mem_offset_of_vaddr(elf, addr);
		const uint8_t *b;
		LibRecord *r;
		if (off < 0) die("library record at 0x%llx is not inside any segment", (unsigned long long)addr);
		if ((uint64_t)off + EXPORT_RECORD_SIZE > elf->size)
			die("library record at 0x%llx runs past the end of the file", (unsigned long long)addr);
		b = elf->data + off;
		v = xrealloc(v, sizeof(LibRecord) * (n + 1));
		r = &v[n++];
		r->vaddr = addr;
		r->size = b[LR_SIZE];
		r->version = rd16(b + LR_VERSION);
		r->attributes = rd16(b + LR_ATTRIBUTES);
		r->num_func = rd16(b + LR_NUM_FUNC);
		r->num_var = rd16(b + LR_NUM_VAR);
		r->num_tlsvar = rd16(b + LR_NUM_TLSVAR);
		r->name_ptr = rd32(b + LR_NAME);
		r->nids_ptr = rd32(b + LR_NIDS);
		r->addrs_ptr = rd32(b + LR_ADDRS);
		addr += r->size ? r->size : LIB_RECORD_SIZE;
	}
	*out = v;
	return n;
}

const char *record_name(const Elf *elf, uint32_t ptr)
{
	return cstr_at(elf, mem_offset_of_vaddr(elf, ptr));
}

/* Fill in num_func of every .lib.stub (import) record, exactly as sprxlinker
   does for executables: each record owns a run of .rodata.sceFNID that ends
   where the next record's run starts, or at the end of the section. */
int fixup_import_counts(const Elf *elf, uint8_t *data)
{
	const Shdr *stub = elf_section(elf, ".lib.stub");
	const Shdr *fnid;
	uint64_t fnid_end, off, limit;
	uint64_t *recs = NULL;
	size_t n = 0, i, j;
	int patched = 0;

	if (!stub || stub->sh_size == 0) return 0;
	fnid = elf_section(elf, ".rodata.sceFNID");
	if (!fnid) die(".lib.stub is present but .rodata.sceFNID is missing");
	fnid_end = fnid->sh_addr + fnid->sh_size;
	if (stub->sh_offset > elf->size || elf->size - stub->sh_offset < stub->sh_size)
		die(".lib.stub runs past the end of the file");

	off = stub->sh_offset;
	limit = stub->sh_offset + stub->sh_size;
	while (off + LIB_RECORD_SIZE <= limit) {
		recs = xrealloc(recs, sizeof(uint64_t) * (n + 1));
		recs[n++] = off;
		off += data[off + LR_SIZE] ? data[off + LR_SIZE] : LIB_RECORD_SIZE;
	}
	for (i = 0; i < n; i++) {
		uint32_t nids = rd32(data + recs[i] + LR_NIDS);
		uint64_t end = fnid_end;
		uint16_t count;
		for (j = 0; j < n; j++) {
			uint32_t other = rd32(data + recs[j] + LR_NIDS);
			if (j != i && other >= nids && other < end) end = other;
		}
		if (end < nids) die("import record at file offset 0x%llx points past .rodata.sceFNID", (unsigned long long)recs[i]);
		count = (uint16_t)((end - nids) / 4);
		if (rd16(data + recs[i] + LR_NUM_FUNC) != count) {
			wr16(data + recs[i] + LR_NUM_FUNC, count);
			patched++;
		}
	}
	free(recs);
	return patched;
}
