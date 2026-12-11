/* main.c - prxgen command line. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prxgen.h"

static void usage(FILE *f)
{
	fprintf(f,
		"prxgen %s - build CellOS Lv-2 relocatable modules (PRX) for PSL1GHT\n"
		"\n"
		"usage:\n"
		"  prxgen build <input.elf> -o <output.prx> [--name <name>] [--version <major.minor>]\n"
		"               [--attributes <n>] [--allow-unrelocated-module-info] [-q]\n"
		"      Convert the unstripped `-Wl,-q -T lv2-prx.ld' link output into a PRX.\n"
		"      Name, version and attributes default to SYS_MODULE_INFO when declared\n"
		"      (version 1.0 and attributes 0 otherwise) and must agree with it.\n"
		"  prxgen check <module.prx>\n"
		"      Validate a module, including a load simulation; non-zero exit on errors.\n"
		"  prxgen exports <module.prx> [-o <file>] [--library <name>] [--format h|yaml]\n"
		"                 [--config <config.h>]\n"
		"      Print the export table as a stub-library exports.h (default) or YAML;\n"
		"      --config also writes the stub library's config.h (ppu/sprx/common).\n"
		"  prxgen nid <name>...\n"
		"      Print the NID computed from each function name.\n"
		"  prxgen nids <list.nids> [-o <exports.h>]\n"
		"      Turn a list of names (NIDs computed) and explicit `name 0xNID' entries\n"
		"      into a stub-library exports.h; see ppu/sprx/libvsh for the format.\n"
		"  prxgen --version | --help\n",
		PRXGEN_VERSION);
}

static int parse_int(const char *s, int max, const char *what)
{
	char *end;
	long v;
	if (!s || !*s) die("missing value for %s", what);
	v = strtol(s, &end, 0);
	if (*end || v < 0 || v > max) die("invalid %s '%s'", what, s);
	return (int)v;
}

static const char *need(int argc, char **argv, int *i)
{
	if (*i + 1 >= argc) die("option %s needs a value", argv[*i]);
	return argv[++*i];
}

int main(int argc, char **argv)
{
	const char *cmd;
	int i;

	if (argc < 2) {
		usage(stderr);
		return 2;
	}
	cmd = argv[1];
	if (!strcmp(cmd, "--help") || !strcmp(cmd, "-h")) {
		usage(stdout);
		return 0;
	}
	if (!strcmp(cmd, "--version") || !strcmp(cmd, "-V")) {
		printf("prxgen %s\n", PRXGEN_VERSION);
		return 0;
	}

	if (!strcmp(cmd, "nid"))
		return cmd_nid(argc - 2, argv + 2);
	if (!strcmp(cmd, "nids")) {
		const char *input = NULL, *output = NULL;
		for (i = 2; i < argc; i++) {
			if (!strcmp(argv[i], "-o") || !strcmp(argv[i], "--output")) output = need(argc, argv, &i);
			else if (argv[i][0] == '-') die("nids: unknown option %s", argv[i]);
			else if (!input) input = argv[i];
			else die("nids: more than one input");
		}
		if (!input) die("nids: missing input list");
		return cmd_nids(input, output);
	}

	if (!strcmp(cmd, "build")) {
		BuildOptions o;
		memset(&o, 0, sizeof(o));
		for (i = 2; i < argc; i++) {
			const char *a = argv[i];
			if (!strcmp(a, "-o") || !strcmp(a, "--output")) o.output = need(argc, argv, &i);
			else if (!strcmp(a, "--name")) o.name = need(argc, argv, &i);
			else if (!strcmp(a, "--version")) {
				const char *v = need(argc, argv, &i), *dot = strchr(v, '.');
				char major[16];
				if (!dot || (size_t)(dot - v) >= sizeof(major)) die("version '%s' is not in major.minor form", v);
				memcpy(major, v, (size_t)(dot - v));
				major[dot - v] = 0;
				o.version_major = parse_int(major, 255, "version");
				o.version_minor = parse_int(dot + 1, 255, "version");
				o.have_version = 1;
			} else if (!strcmp(a, "--attributes")) {
				o.attributes = parse_int(need(argc, argv, &i), 0xFFFF, "attributes");
				o.have_attributes = 1;
			} else if (!strcmp(a, "--allow-unrelocated-module-info")) o.allow_unrelocated_module_info = 1;
			else if (!strcmp(a, "-q") || !strcmp(a, "--quiet")) o.quiet = 1;
			else if (!strcmp(a, "--test-skip-descriptors")) o.test_skip_descriptors = 1; /* undocumented: tests/run.sh */
			else if (a[0] == '-') die("unknown option '%s' for build", a);
			else if (!o.input) o.input = a;
			else die("unexpected argument '%s'", a);
		}
		if (!o.input) die("build: missing input ELF");
		if (!o.output) die("build: missing -o <output>");
		return cmd_build(&o);
	}

	if (!strcmp(cmd, "check")) {
		if (argc != 3 || argv[2][0] == '-') die("usage: prxgen check <module.prx>");
		if (!cmd_check(argv[2])) {
			fprintf(stderr, "%s: %s is not a loadable module\n", prxgen_prog, argv[2]);
			return 1;
		}
		return 0;
	}

	if (!strcmp(cmd, "exports")) {
		const char *input = NULL, *output = NULL, *library = NULL, *config = NULL;
		int yaml = 0;
		for (i = 2; i < argc; i++) {
			const char *a = argv[i];
			if (!strcmp(a, "-o") || !strcmp(a, "--output")) output = need(argc, argv, &i);
			else if (!strcmp(a, "--library")) library = need(argc, argv, &i);
			else if (!strcmp(a, "--config")) config = need(argc, argv, &i);
			else if (!strcmp(a, "--format")) {
				const char *fmt = need(argc, argv, &i);
				if (!strcmp(fmt, "yaml")) yaml = 1;
				else if (strcmp(fmt, "h")) die("unknown format '%s' (h or yaml)", fmt);
			} else if (a[0] == '-') die("unknown option '%s' for exports", a);
			else if (!input) input = a;
			else die("unexpected argument '%s'", a);
		}
		if (!input) die("exports: missing input module");
		if (config && yaml) die("exports: --config goes with the exports.h format, not yaml");
		return cmd_exports(input, output, library, yaml, config);
	}

	usage(stderr);
	die("unknown command '%s'", cmd);
}
