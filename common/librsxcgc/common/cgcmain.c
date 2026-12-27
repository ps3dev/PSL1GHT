/****************************************************************************\
Copyright (c) 2002, NVIDIA Corporation.

NVIDIA Corporation("NVIDIA") supplies this software to you in
consideration of your agreement to the following terms, and your use,
installation, modification or redistribution of this NVIDIA software
constitutes acceptance of these terms.  If you do not agree with these
terms, please do not use, install, modify or redistribute this NVIDIA
software.

In consideration of your agreement to abide by the following terms, and
subject to these terms, NVIDIA grants you a personal, non-exclusive
license, under NVIDIA's copyrights in this original NVIDIA software (the
"NVIDIA Software"), to use, reproduce, modify and redistribute the
NVIDIA Software, with or without modifications, in source and/or binary
forms; provided that if you redistribute the NVIDIA Software, you must
retain the copyright notice of NVIDIA, this notice and the following
text and disclaimers in all such redistributions of the NVIDIA Software.
Neither the name, trademarks, service marks nor logos of NVIDIA
Corporation may be used to endorse or promote products derived from the
NVIDIA Software without specific prior written permission from NVIDIA.
Except as expressly stated in this notice, no other rights or licenses
express or implied, are granted by NVIDIA herein, including but not
limited to any patent rights that may be infringed by your derivative
works or by other works in which the NVIDIA Software may be
incorporated. No hardware is licensed hereunder. 

THE NVIDIA SOFTWARE IS BEING PROVIDED ON AN "AS IS" BASIS, WITHOUT
WARRANTIES OR CONDITIONS OF ANY KIND, EITHER EXPRESS OR IMPLIED,
INCLUDING WITHOUT LIMITATION, WARRANTIES OR CONDITIONS OF TITLE,
NON-INFRINGEMENT, MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE, OR
ITS USE AND OPERATION EITHER ALONE OR IN COMBINATION WITH OTHER
PRODUCTS.

IN NO EVENT SHALL NVIDIA BE LIABLE FOR ANY SPECIAL, INDIRECT,
INCIDENTAL, EXEMPLARY, CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED
TO, LOST PROFITS; PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF
USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) OR ARISING IN ANY WAY
OUT OF THE USE, REPRODUCTION, MODIFICATION AND/OR DISTRIBUTION OF THE
NVIDIA SOFTWARE, HOWEVER CAUSED AND WHETHER UNDER THEORY OF CONTRACT,
TORT (INCLUDING NEGLIGENCE), STRICT LIABILITY OR OTHERWISE, EVEN IF
NVIDIA HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
\****************************************************************************/

//
// cgcmain.c
//

#include <assert.h>
#include <setjmp.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "slglobals.h"
#include "rsx_fp_hal.h"
#include "rsx_arena.h"

// Profile registration functions:

int RegisterProfiles_generic(void);
int RegisterProfile_rsx_vp(void);
int RegisterProfile_rsx_fp(void);

static int (*RegistrationFunctions[])(void) = {
    RegisterProfiles_generic,
    RegisterProfile_rsx_vp,
    RegisterProfile_rsx_fp
};

int CommandLineArgs(int argc, char **argv, int pass);

///////////////////////////////////// The library, as needed: //////////////////////////////////

/*
 * StdlibStream() - The library's tokens a compilation needs: of its functions (StdlibChunk),
 *         only those the program's text names, and those these call; the rest, which would cost
 *         most of a small program's compilation, are left out (their newlines kept, so that the
 *         library's lines stay). Any name the program can reach is a word of its text: stream
 *         in (rewound after), else file fileName; the files that #includes; the -D options of
 *         argv. Where that can't be told (the program from stdin, "##" in it), the whole library.
 */

typedef struct lUse {
    unsigned char *need;            // stdlib_cg_names marked
    int *queue, numQueue;           // marked, their chunks not looked at yet
    int all;
} lUse;

static int lNameOf(const char *w, int len)
{
    int lo = 0, hi = stdlib_cg_numnames - 1;

    while (lo <= hi) {
        int mid = (lo + hi) / 2, d = strncmp(stdlib_cg_names[mid].name, w, len);

        if (!d && stdlib_cg_names[mid].name[len])
            d = 1;
        if (!d)
            return mid;
        if (d < 0)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return -1;
} // lNameOf

static void lNeed(lUse *u, int name)
{
    if (name >= 0 && !u->need[name]) {
        u->need[name] = 1;
        u->queue[u->numQueue++] = name;
    }
} // lNeed

static int lWordChar(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
} // lWordChar

/* all of an open stream (the C library's allocation, not memory.h's), its size in *n */
static char *lReadAll(FILE *f, size_t *n)
{
    size_t max = 4096, got;
    char *buf = (malloc)(max);

    *n = 0;
    while (buf && (got = fread(buf + *n, 1, max - *n, f)) > 0) {
        *n += got;
        if (*n == max) {
            char *more = (realloc)(buf, max * 2);

            if (!more)
                (free)(buf);
            buf = more;
            max *= 2;
        }
    }
    return buf;
} // lReadAll

static void lUseFile(lUse *u, FILE *f, const char *path, int depth);

/* the text of the file path (NULL: the working directory's), depth #includes down */
static void lUseText(lUse *u, const char *t, size_t n, const char *path, int depth)
{
    size_t i = 0, j;

    while (i < n && !u->all) {
        if (lWordChar(t[i])) {
            for (j = i; j < n && lWordChar(t[j]); j++)
                ;
            if (t[i] < '0' || t[i] > '9')
                lNeed(u, lNameOf(t + i, (int) (j - i)));
            // f1tex2D .. x4texRECTproj: declared from the lookup (TypedLookup, support.c)
            if (j - i > 5 && strchr("fhx", t[i]) && t[i + 1] >= '1' && t[i + 1] <= '4' &&
                !strncmp(t + i + 2, "tex", 3))
                lNeed(u, lNameOf(t + i + 2, (int) (j - i - 2)));
            i = j;
            continue;
        }
        if (t[i] == '#') {
            if (i + 1 < n && t[i + 1] == '#') {
                u->all = 1;         // (a name pasted together)
                break;
            }
            for (j = i + 1; j < n && (t[j] == ' ' || t[j] == '\t'); j++)
                ;
            if (n - j > 7 && !strncmp(t + j, "include", 7) && !lWordChar(t[j + 7])) {
                char file[1024], found[4096], last;
                size_t k, len;

                for (j += 7; j < n && (t[j] == ' ' || t[j] == '\t'); j++)
                    ;
                if (j < n && (t[j] == '"' || t[j] == '<')) {
                    last = t[j] == '"' ? '"' : '>';
                    for (k = ++j; k < n && t[k] != last && t[k] != '\n'; k++)
                        ;
                    len = k - j;
                    if (k < n && t[k] == last && len < sizeof(file)) {
                        memcpy(file, t + j, len);
                        file[len] = 0;
                        // (not found: the compilation reports it)
                        if (depth < 32)
                            lUseFile(u, OpenIncludeFile(file, last == '"', path, "rb", found,
                                                        sizeof(found)), found, depth + 1);
                    }
                }
            }
        }
        i++;
    }
} // lUseText

/* the names in an open file f (closed here; NULL: none), opened by path */
static void lUseFile(lUse *u, FILE *f, const char *path, int depth)
{
    char *text;
    size_t n;

    if (!f)
        return;                     // (the compilation reports what is wrong)
    text = lReadAll(f, &n);
    fclose(f);
    if (!text) {
        u->all = 1;
        return;
    }
    lUseText(u, text, n, path, depth);
    (free)(text);
} // lUseFile

static TokenStream lStdlib;
static TokenBlock *lStdlibBlocks;

static void FreeStdlibStream(void);

static TokenStream *StdlibStream(FILE *in, const char *fileName, int argc, char **argv)
{
    static unsigned char newlines[256];
    unsigned char *inc;
    TokenBlock *b = NULL;
    lUse u;
    int i, k, lines, end = -1;

    FreeStdlibStream();
    memset(&u, 0, sizeof(u));
    for (i = lines = 0; i < stdlib_cg_numchunks; i++)
        lines += stdlib_cg_chunks[i].lines;
    u.need = (calloc)(stdlib_cg_numnames + stdlib_cg_numchunks, 1);
    u.queue = (malloc)((stdlib_cg_numnames + 1) * sizeof(int));
    // a block a chunk, and one of newlines before each, more for many of them
    lStdlibBlocks = (malloc)((2 * stdlib_cg_numchunks + lines / sizeof(newlines) + 1) *
                             sizeof(TokenBlock));
    if (!u.need || !u.queue || !lStdlibBlocks) {
        (free)(u.need);
        (free)(u.queue);
        (free)(lStdlibBlocks);
        lStdlibBlocks = NULL;
        return &stdlib_cg_stream;
    }
    inc = u.need + stdlib_cg_numnames;
    for (i = 1; i < argc; i++)
        if (argv[i][0] == '-' && argv[i][1] == 'D')
            lUseText(&u, argv[i] + 2, strlen(argv[i] + 2), NULL, 0);
    if (in) {
        size_t n;
        int seek = !fseek(in, 0, SEEK_CUR);
        char *text = seek ? lReadAll(in, &n) : NULL;

        if ((seek && fseek(in, 0, SEEK_SET)) || !text)      // (rewound without the text too)
            u.all = 1;              // (not rewound: the compilation then reports an empty program)
        else
            lUseText(&u, text, n, Cg->options.sourceFileName, 0);
        (free)(text);
    } else if (fileName) {
        lUseFile(&u, fopen(fileName, "rb"), fileName, 0);
    } else {
        u.all = 1;
    }
    // the chunks: those always fed, those filed under the names needed, and what they read
    // (inc 1: fed, 2: what it reads needed too)
    for (i = 0; i < stdlib_cg_numchunks; i++) {
        const StdlibChunk *c = &stdlib_cg_chunks[i];

        if (c->always || u.all)
            inc[i] = 1;
        if (c->always == 1 && !u.all) {
            inc[i] = 2;
            for (k = 0; k < c->numRefs; k++)
                lNeed(&u, stdlib_cg_refs[c->firstRef + k]);
        }
    }
    while (u.numQueue > 0 && !u.all) {
        const StdlibName *nm = &stdlib_cg_names[u.queue[--u.numQueue]];

        for (i = 0; i < nm->num; i++) {
            int ci = stdlib_cg_namechunks[nm->first + i];
            const StdlibChunk *c = &stdlib_cg_chunks[ci];

            if (inc[ci] < 2) {
                inc[ci] = 2;
                for (k = 0; k < c->numRefs; k++)
                    lNeed(&u, stdlib_cg_refs[c->firstRef + k]);
            }
        }
    }
    // blocks: runs of the token data, and newlines for the chunks between
    if (!newlines[0])
        memset(newlines, '\n', sizeof(newlines));
    memset(&lStdlib, 0, sizeof(lStdlib));
    lStdlib.name = stdlib_cg_stream.name;
    for (i = lines = 0; i <= stdlib_cg_numchunks; i++) {
        const StdlibChunk *c = i < stdlib_cg_numchunks ? &stdlib_cg_chunks[i] : NULL;

        if (c && !inc[i]) {
            lines += c->lines;
            continue;
        }
        while (lines > 0) {
            TokenBlock *nb = &lStdlibBlocks[b ? b - lStdlibBlocks + 1 : 0];

            nb->count = nb->max = lines < (int) sizeof(newlines) ? lines : (int) sizeof(newlines);
            nb->data = newlines;
            lines -= nb->count;
            end = -1;
            if (b)
                b->next = nb;
            else
                lStdlib.head = nb;
            b = nb;
        }
        if (!c || !c->size)
            continue;
        if (end == c->start) {
            b->count += c->size;    // (continues the last run)
            b->max = b->count;
        } else {
            TokenBlock *nb = &lStdlibBlocks[b ? b - lStdlibBlocks + 1 : 0];

            nb->count = nb->max = c->size;
            nb->data = stdlib_cg_stream.head->data + c->start;
            nb->current = 0;
            if (b)
                b->next = nb;
            else
                lStdlib.head = nb;
            b = nb;
        }
        end = c->start + c->size;
    }
    if (b)
        b->next = NULL;
    lStdlib.current = lStdlib.head;
    (free)(u.need);
    (free)(u.queue);
    return &lStdlib;
} // StdlibStream

/*
 * FreeStdlibStream() - Frees what the last StdlibStream allocated, once the parser has read it.
 */

static void FreeStdlibStream(void)
{
    (free)(lStdlibBlocks);
    lStdlibBlocks = NULL;
} // FreeStdlibStream

#if !defined(RSXCGC_LIBRARY)

int main(int argc, char **argv)
{
    return CgcCompile(argc, argv, NULL, NULL, NULL, NULL);
} // main

#endif // !defined(RSXCGC_LIBRARY)

/*
 * CgcCompile() - One compilation, as the command line arguments argv ask for (argv[0] is not
 *         read). The command line passes no streams: the source is the file named in argv, the
 *         program goes to the -o file or stdout and the messages to stdout. The library passes
 *         inStream (the source, named sourceName in messages), outStream and listStream; the
 *         compilation then closes all three and frees what it allocated, and a fatal error
 *         returns here instead of exiting.
 *
 *         Returns the number of errors; 1 if the compiler could not start.
 */

int CgcCompile(int argc, char **argv, FILE *inStream, const char *sourceName, FILE *outStream,
               FILE *listStream)
{
    const char *copyright = "(c) 2001-2002 NVIDIA Corp.";
    jmp_buf fatal;
    volatile int numerrors = 1, library = inStream != NULL, inputSet = 0;
    int ii;

    if (!InitCgStruct()) {
        if (library) {
            fprintf(listStream, OPENSL_TAG ": out of memory\n");
            fclose(inStream);
            fclose(outStream);
            fclose(listStream);
        }
        return 1;
    }
    Cg->options.OptLevel = 3;
    RsxArenaFailed = OutOfMemory;
    if (library) {
        Cg->options.inStream = inStream;
        Cg->options.outStream = outStream;
        Cg->options.listStream = listStream;
        Cg->options.listfd = listStream;
        Cg->options.OptLevel = 1;       // (the library's default: it may run on the console)
        Cg->fatalJump = &fatal;
        if (setjmp(fatal)) {
            numerrors = Cg->errorCount ? Cg->errorCount : 1;
            if (Cg->options.OutputFileOpen)
                CloseOutputFiles("Compilation terminated due to fatal error");
            goto done;
        }
    }
    if (!CommandLineArgs(argc, argv, 0))
        goto done;
    if (!InitAtomTable(atable, 0)) {
        fprintf(CgMessageFile(), OPENSL_TAG ": atom table initialization failed.\n");
        goto done;
    }
    if (!InitScanner(Cg))
        goto done;
    for (ii = 0; ii < sizeof(RegistrationFunctions)/sizeof(RegistrationFunctions[0]); ii++)
        RegistrationFunctions[ii]();
    if (!CommandLineArgs(argc, argv, 1))
        goto done;
    if (!InitTokenStreams(Cg))
        goto done;
    if (!InitSymbolTable(Cg))
        goto done;
    if (library) {
        Cg->options.sourceFileName = sourceName;
        inputSet = SetInputStream(inStream, sourceName);
        if (!inputSet)
            goto done;
    } else if (!SetInputFile(Cg->options.sourceFileName)) {
        goto done;
    }
    if (Cg->options.PrintVersion) {
        fprintf(CgMessageFile(), OPENSL_TAG ": version %d.%d.%04d%s, build date %s %s.\n",
            HSL_VERSION, HSL_SUB_VERSION, HSL_SUB_SUB_VERSION, NDA_STRING, Build_Date, Build_Time);
    }
#if defined(CGC_ENABLE_TOOLS)
    if (Cg->options.Tokenize) {
        TokenizeInput();
    } else
#endif // defined(CGC_ENABLE_TOOLS)
    {
        if (!OpenListFile())
            goto done;
        if (!OpenOutputFile())
            goto done;
        PrintOptions(argc, argv);
        if (!Cg->options.NoStdlib) {
            // (the functions of the library the program can call: StdlibStream)
            if (!ReadFromTokenStream(StdlibStream(library ? inStream : NULL,
                                                  library ? NULL : Cg->options.sourceFileName,
                                                  argc, argv),
                                     LookUpAddString(atable, "<stdlib>"),
                                     StartGlobalScope))
            {
                goto done;
            }
        } else
            StartGlobalScope(Cg);
        #if defined(_DEBUG) || defined(__GNUC__)
            yyparse();
        #else
            __try {
                yyparse();
            } __except(1) {
                FatalError("*** exception during compilation ***");
            }
        #endif
        FreeStdlibStream();
        CompileProgram(Cg, Cg->tokenLoc, CurrentScope);
        numerrors = FreeScanner(Cg);
        while (CurrentScope) {
            if (Cg->options.DumpParseTree)
                PrintScopeDeclarations();
            PopScope();
        }
        if (Cg->options.DumpAtomTable)
            PrintAtomTable(atable);
    }
    if (!library) {
        FreeSymbolTable(Cg);
        FreeAtomTable(atable);
    }
    if (Cg->options.outfd && (fflush(Cg->options.outfd) || ferror(Cg->options.outfd))) {
        fprintf(CgMessageFile(), OPENSL_TAG ": cannot write the program\n");
        numerrors++;
        Cg->errorCount++;
    }
    if (!WriteDependencies()) {
        numerrors++;
        Cg->errorCount++;               // (so the program file goes too)
    }
    CloseOutputFiles("End of program");
done:
    FreeStdlibStream();
    ResetDependencies();
    ResetFunctionMessages();
    if (library) {
        Cg->fatalJump = NULL;
        if (inputSet)
            FreeInputSources();         // closes the source if the scanner did not reach its end
        else
            fclose(inStream);
        if (Cg->options.OutputFileOpen) {
            Cg->options.OutputFileOpen = 0;
            fclose(Cg->options.outfd);
        } else if (Cg->options.outfd != outStream) {
            fclose(outStream);          // never opened as the output
        }
        fclose(listStream);
        CgcFreeState();
    }
    return numerrors;
} // CgcCompile

void PrintHelp()
{
    slProfile *lProfile;
    int ii;

    fprintf(CgMessageFile(), "usage: rsx-cgc [-quiet] [-nocode] [-nostdlib] [-longprogs] [-v] [-Dmacro[=value]] [-Idir]\n           [-profile id] [-entry id] [-O1|-O2|-O3]\n           [-o ofile] [-bin] [-MD [-MF dfile] [-MP]] [file.cg]\n");
    fprintf(CgMessageFile(), "  -bin  write the RSX shader binary (rsxShaderProgram: .vpo for profile rsx_vp, .fpo for\n");
    fprintf(CgMessageFile(), "        rsx_fp) to ofile instead of assembly\n");
    fprintf(CgMessageFile(), "  -Idir  look for #include files in dir too: \"file\" first next to the file that\n");
    fprintf(CgMessageFile(), "        includes it, then, like <file>, in the -I directories in their order\n");
    fprintf(CgMessageFile(), "  -MD  write a make rule \"ofile: file.cg includes...\" to ofile with .d for its extension\n");
    fprintf(CgMessageFile(), "        (-MF dfile: to dfile); -MP adds an empty rule for each include. After errors\n");
    fprintf(CgMessageFile(), "        ofile is removed and the rule file kept as it was\n");
    fprintf(CgMessageFile(), "  -O1, -O2, -O3  rsx_fp: how far to optimize the program. A higher level gives programs\n");
    fprintf(CgMessageFile(), "        that take fewer cycles, and takes longer to compile:\n");
    fprintf(CgMessageFile(), "          -O1  optimize (-O is the same)\n");
    fprintf(CgMessageFile(), "          -O2  optimize more: about twice the compile time of -O1\n");
    fprintf(CgMessageFile(), "          -O3  optimize most: about twelve times the compile time of -O1\n");
    fprintf(CgMessageFile(), "        Default: -O3 (the library: -O1)\n");
    fprintf(CgMessageFile(), "  -regcount n  rsx_fp: declare at least n registers (default 2). A program drawn into\n");
    fprintf(CgMessageFile(), "        n - 1 render targets needs n: COLOR1-COLOR3 are exported from R2-R4\n");
#if defined(CGC_DEBUG_THE_COMPILER)
    fprintf(CgMessageFile(), "           [-atom] [-scan] [-tree] [-node] [-final] [-trap] [-comments] [-cdbg0]\n");
#endif
    fprintf(CgMessageFile(), "supported profiles:\n");
    ii = 0;
    while ((lProfile = EnumerateProfiles(ii++)))
        fprintf(CgMessageFile(), "    \"%s\"\n", GetAtomString(atable, lProfile->name));
} // PrintHelp

/* -MD (with no -MF: the -o file's name with .d for its extension) */
static int lDepWanted;
static char lDepName[4096];

int CommandLineArgs(int argc, char **argv, int pass)
{
    int ii;

    if (pass == 0) {
        Cg->options.argc = argc;
        Cg->options.argv = argv;
        lDepWanted = 0;
    }
    for (ii = 1; ii < argc; ii++) {
        if (argv[ii][0] == '-') {
            if (!strcmp(argv[ii], "-debug")) {
                if (pass == 0)
                    Cg->options.DebugMode = 1;
            } else if (!strcmp(argv[ii], "-quiet") || !strcmp(argv[ii], "-q")) {
                if (pass == 0)
                    Cg->options.Quiet = 1;
            } else if (!strcmp(argv[ii], "-nocode")) {
                if (pass == 0)
                    Cg->options.NoCodeGen = 1;
            } else if (!strcmp(argv[ii], "-nowarn")) {
                if (pass == 0)
                    Cg->options.NoWarnings = 1;
            } else if (!strcmp(argv[ii], "-nostdlib")) {
                if (pass == 0)
                    Cg->options.NoStdlib = 1;
            } else if (!strcmp(argv[ii], "-error")) {
                if (pass == 0)
                    Cg->options.ErrorMode = 1;
            } else if (!strcmp(argv[ii], "-longprogs")) {
                if (pass == 0)
                    Cg->options.AllowLongPrograms = 1;
            } else if (!strcmp(argv[ii], "-bin")) {
                if (pass == 0)
                    Cg->options.BinaryOutput = 1;
            } else if (!strcmp(argv[ii], "-posinv")) {
                if (pass == 0)
                    Cg->options.PositionInvariant = 1;
            } else if (!strncmp(argv[ii], "-O", 2)) {
                if (pass == 0) {
                    const char *level = argv[ii][2] ? argv[ii] + 2 : "1";

                    if (*level < '1' || *level > '3' || level[1]) {
                        fprintf(CgMessageFile(), OPENSL_TAG ": \"%s\": the levels are -O1, -O2 and -O3\n", argv[ii]);
                        return 0;
                    }
                    Cg->options.OptLevel = *level - '0';
                }
            } else if (!strcmp(argv[ii], "-regcount")) {
                ii++;
                if (pass == 0) {
                    char *end = NULL;
                    long n = ii < argc ? strtol(argv[ii], &end, 10) : 0;

                    if (ii >= argc || end == argv[ii] || *end || n < 1 || n > RSX_FP_MAX_TEMPS) {
                        fprintf(CgMessageFile(), OPENSL_TAG ": \"-regcount\" needs a register count from 1 to %d\n",
                                RSX_FP_MAX_TEMPS);
                        return 0;
                    }
                    Cg->options.MinRegisterCount = (int) n;
                }
            } else if (!strcmp(argv[ii], "-MD")) {
                lDepWanted = 1;
            } else if (!strcmp(argv[ii], "-MP")) {
                Cg->options.DepPhony = 1;
            } else if (!strncmp(argv[ii], "-MF", 3)) {
                const char *name = argv[ii][3] ? argv[ii] + 3 : ++ii < argc ? argv[ii] : "";

                if (!*name) {
                    if (pass == 0)
                        fprintf(CgMessageFile(), OPENSL_TAG ": missing file name after \"-MF\"\n");
                    return 0;
                }
                lDepWanted = 1;
                Cg->options.DepFileName = name;
            } else if (!strcmp(argv[ii], "-v")) {
                if (pass == 0)
                    Cg->options.PrintVersion = 1;
#if defined(CGC_ENABLE_TOOLS)
            } else if (!strcmp(argv[ii], "-tokenize")) {
                if (pass == 0)
                    Cg->options.Tokenize = 1;
#endif // defined(CGC_ENABLE_TOOLS)
#if defined(CGC_DEBUG_THE_COMPILER)
            } else if (!strcmp(argv[ii], "-atom")) {
                if (pass == 0)
                    Cg->options.DumpAtomTable = 1;
            } else if (!strcmp(argv[ii], "-scan")) {
                if (pass == 0)
                    Cg->options.TraceScanner = 1;
            } else if (!strcmp(argv[ii], "-tree")) {
                if (pass == 0)
                    Cg->options.DumpParseTree = 1;
            } else if (!strcmp(argv[ii], "-node")) {
                if (pass == 0)
                    Cg->options.DumpNodeTree = 1;
            } else if (!strcmp(argv[ii], "-final")) {
                if (pass == 0)
                    Cg->options.DumpFinalTree = 1;
            } else if (!strcmp(argv[ii], "-trap")) {
                if (pass == 0)
                    Cg->options.TrapOnError = 1;
            } else if (!strcmp(argv[ii], "-comments")) {
                if (pass == 0)
                    Cg->options.Comments = 1;
            } else if (!strcmp(argv[ii], "-cdbg0")) {
                if (pass == 0)
                    Cg->DebugLevel = 0;
            } else if (!strcmp(argv[ii], "-cdbg1")) {
                if (pass == 0)
                    Cg->DebugLevel = 1;
            } else if (!strcmp(argv[ii], "-cdbg2")) {
                if (pass == 0)
                    Cg->DebugLevel = 2;
            } else if (!strcmp(argv[ii], "-cdbg3")) {
                if (pass == 0)
                    Cg->DebugLevel = 3;
#endif // defined(CGC_DEBUG_THE_COMPILER)
            } else if (!strcmp(argv[ii], "-o")) {
                ii++;
                if (pass == 0) {
                    if (ii < argc) {
                        Cg->options.outputFileName = argv[ii];
                    } else {
                        fprintf(CgMessageFile(), OPENSL_TAG ": missing output file after \"-o\"\n");
                        return 0;
                    }
                }
            } else if (!strcmp(argv[ii], "-l")) {
                ii++;
                if (pass == 0) {
                    if (ii < argc) {
                        Cg->options.listFileName = argv[ii];
                    } else {
                        fprintf(CgMessageFile(), OPENSL_TAG ": missing listing file after \"-l\"\n");
                        return 0;
                    }
                }
            } else if (!strcmp(argv[ii], "-help") || !strcmp(argv[ii], "-h")) {
                if (pass == 1)
                    PrintHelp();
            } else if (!strcmp(argv[ii], "-profile")) {
                ii++;
                if (pass == 0) {
                    if (ii < argc) {
                        if (Cg->options.profileString) {
                            fprintf(CgMessageFile(), OPENSL_TAG ": multiple profiles\n");
                            return 0;
                        }
                        Cg->options.profileString = argv[ii];
                    } else {
                        fprintf(CgMessageFile(), OPENSL_TAG ": missing profile name after \"-profile\"\n");
                        return 0;
                    }
                }
            } else if (!strcmp(argv[ii], "-entry")) {
                ii++;
                if (pass == 0) {
                    if (ii < argc) {
                        if (Cg->options.entryName) {
                            fprintf(CgMessageFile(), OPENSL_TAG ": multiple entries\n");
                            return 0;
                        }
                        Cg->options.entryName = argv[ii];
                    } else {
                        fprintf(CgMessageFile(), OPENSL_TAG ": missing entry name after \"-entry\"\n");
                        return 0;
                    }
                }
            } else if (argv[ii][1] == 'I') {
                if (!*IncludeDirArg(argv, argc, &ii)) {
                    if (pass == 0)
                        fprintf(CgMessageFile(), OPENSL_TAG ": missing directory after \"-I\"\n");
                    return 0;
                }
            } else if (argv[ii][1] == 'D') {
                if (pass == 1) {
                    if (!PredefineMacro(argv[ii]+2)) {
                        fprintf(CgMessageFile(), OPENSL_TAG ": bad argument: \"%s\"\n", argv[ii]);
                        return 0;
                    }
                }
            } else {
                if (pass == 1) {
                    fprintf(CgMessageFile(), OPENSL_TAG ": bad argument: \"%s\"\n", argv[ii]);
                    PrintHelp();
                    return 0;
                }
            }
        } else {
            if (pass == 1) {
                if (Cg->options.sourceFileName) {
                    fprintf(CgMessageFile(), OPENSL_TAG ": multiple input files: \"%s\" \"%s\" ...\n",
                            Cg->options.sourceFileName, argv[ii]);
                    return 0;
                } else {
                    Cg->options.sourceFileName = argv[ii];
                }
            }
        }
    }
    if (pass == 0) {
        if (Cg->options.profileString == NULL) {
            Cg->options.profileString = "generic";
        }
        if (Cg->options.entryName == NULL)
            Cg->options.entryName = "main";
    }
    if (pass == 1) {
        if (!InitHAL(Cg->options.profileString, Cg->options.entryName)) {
            fprintf(CgMessageFile(), OPENSL_TAG ": hal initialization failure.\n");
            return 0;
        }
        if (Cg->options.BinaryOutput) {
            if (strcmp(Cg->options.profileString, "rsx_vp") && strcmp(Cg->options.profileString, "rsx_fp")) {
                fprintf(CgMessageFile(), OPENSL_TAG ": -bin is supported by profiles rsx_vp and rsx_fp only\n");
                return 0;
            }
            if (!Cg->options.outputFileName && !Cg->options.outStream) {
                fprintf(CgMessageFile(), OPENSL_TAG ": -bin needs an output file (-o)\n");
                return 0;
            }
        }
        if (lDepWanted) {
            if (Cg->options.outStream) {
                fprintf(CgMessageFile(), OPENSL_TAG ": -MD, -MF and -MP are command line options\n");
                return 0;
            }
            if (!Cg->options.outputFileName) {
                fprintf(CgMessageFile(), OPENSL_TAG ": -MD needs an output file (-o), the target it names\n");
                return 0;
            }
            if (!Cg->options.DepFileName) {
                const char *o = Cg->options.outputFileName, *dot = NULL, *p;
                size_t len;

                for (p = o; *p; p++)
                    if (*p == '.')
                        dot = p;
                    else if (*p == '/' || *p == '\\')
                        dot = NULL;
                len = dot ? (size_t) (dot - o) : strlen(o);
                if (len + 3 > sizeof(lDepName)) {
                    fprintf(CgMessageFile(), OPENSL_TAG ": output file name too long for -MD\n");
                    return 0;
                }
                memcpy(lDepName, o, len);
                strcpy(lDepName + len, ".d");
                Cg->options.DepFileName = lDepName;
            }
        }
    }
    return 1;
} // CommandLineArgs

