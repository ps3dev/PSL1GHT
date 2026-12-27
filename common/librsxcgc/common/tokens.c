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
// tokens.c
//

#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include "slglobals.h"

///////////////////////////////////////////////////////////////////////////////////////////////
//////////////////////// Preprocessor and Token Recorder and Playback: ////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * idstr()
 * Copy a string to a malloc'ed block and convert it into something suitable
 * for an ID
 *
 */

char *idstr(const char *fstr)
{
    size_t len;
    char *str, *t;
    const char *f;

    len = strlen(fstr);
    str = (char *) malloc(len + 1);
    for (f=fstr, t=str; *f; f++) {
        if (isalnum(*f)) *t++ = *f;
        else if (*f == '.' || *f == '/') *t++ = '_';
    }
    *t = 0;
    return str;
} // idstr

/*
 * lCompressToken() -  Rename a token so that most will fit in one byte.
 *
 */

static int lCompressToken(int token)
{
    return token;
} // lCompressToken

/*
 * lExpandToken() -  Expand a token into what the scanner wants.
 *
 */

static int lExpandToken(int token)
{
    return token;
} // lExpandToken

/*
 * lNewBlock()
 *
 */

static TokenBlock *lNewBlock(TokenStream *fTok)
{
    TokenBlock *lBlock;

    lBlock = (TokenBlock *) malloc(sizeof(TokenBlock) + 256);
    lBlock->count = 0;
    lBlock->current = 0;
    lBlock->data = (unsigned char *) lBlock + sizeof(TokenBlock);
    lBlock->max = 256;
    lBlock->next = NULL;
    if (fTok->head) {
        fTok->current->next = lBlock;
    } else {
        fTok->head = lBlock;
    }
    fTok->current = lBlock;
    return lBlock;
} // lNewBlock

/*
 * lAddByte()
 *
 */

static void lAddByte(TokenStream *fTok, unsigned char fVal)
{
    TokenBlock *lBlock;

    lBlock = fTok->current;
    if (lBlock->count >= lBlock->max)
        lBlock = lNewBlock(fTok);
    lBlock->data[lBlock->count++] = fVal;
} // lAddByte

/*
 * lAdd4Bytes() - Record a 4-byte value (an int or a float), least significant byte first
 *         whatever the host's byte order, so that a stream generated on one host (stdlib.c, made
 *         by tokenize) reads back the same on another (the big-endian PPU).
 *
 */

static void lAdd4Bytes(TokenStream *fTok, unsigned char *fVal)
{
    TokenBlock *lBlock;
    unsigned char *pc;
    unsigned int v;

    lBlock = fTok->current;
    if (lBlock->count + 4 > lBlock->max)
        lBlock = lNewBlock(fTok);
    pc = &lBlock->data[lBlock->count];
    lBlock->count += 4;
    memcpy(&v, fVal, 4);
    pc[0] = (unsigned char) v;
    pc[1] = (unsigned char) (v >> 8);
    pc[2] = (unsigned char) (v >> 16);
    pc[3] = (unsigned char) (v >> 24);
} // lAdd4Bytes

/*
 * lReadByte() - Get the next byte from a stream.
 *
 */

static int lReadByte(TokenStream *pTok)
{
    TokenBlock *lBlock;
    int lval = -1;

    lBlock = pTok->current;
    if (lBlock) {
        if (lBlock->current >= lBlock->count) {
            lBlock = lBlock->next;
            if (lBlock)
                lBlock->current = 0;
            pTok->current = lBlock;
        }
        if (lBlock)
            lval = lBlock->data[lBlock->current++];
    }
    return lval;
} // lReadByte

/*
 * lRead4Bytes() - Read a 4-byte value lAdd4Bytes recorded.
 *
 */

static void lRead4Bytes(TokenStream *fTok, unsigned char *fVal)
{
    unsigned int v;

    v = (unsigned int) (lReadByte(fTok) & 0xff);
    v |= (unsigned int) (lReadByte(fTok) & 0xff) << 8;
    v |= (unsigned int) (lReadByte(fTok) & 0xff) << 16;
    v |= (unsigned int) (lReadByte(fTok) & 0xff) << 24;
    memcpy(fVal, &v, 4);
} // lRead4Bytes

/////////////////////////////////////// Global Functions://////////////////////////////////////

/*
 * InitTokenStreams()
 *
 */

int InitTokenStreams(CgStruct *Cg)
{
    return 1;
} // InitTokenStreams

/*
 * NewTokenStream()
 *
 */

TokenStream *NewTokenStream(const char *name)
{
    TokenStream *pTok;

    pTok = (TokenStream *) malloc(sizeof(TokenStream));
    pTok->next = NULL;
    pTok->name = idstr(name);
    pTok->head = NULL;
    pTok->current = NULL;
    lNewBlock(pTok);
    return pTok;
} // NewTokenStream

/*
 * DeleteTokenStream()
 *
 */

void DeleteTokenStream(TokenStream *pTok)
{
    TokenBlock *pBlock, *nBlock;

    if (pTok) {
        pBlock = pTok->head;
        while (pBlock) {
            nBlock = pBlock->next;
            free(pBlock);
            pBlock = nBlock;
        }
        if (pTok->name)
            free(pTok->name);
        free(pTok);
    }
} // DeleteTokenStream

/*
 * RecordToken() - Add a token to the end of a list for later playback or printout.
 *
 */

void RecordToken(TokenStream *pTok, int token)
{
    const char *s;

    // token = lCompressToken(token);
    if (token > 256)
        lAddByte(pTok, (unsigned char)((token & 0x7f) + 0x80));
    else
        lAddByte(pTok, (unsigned char)(token & 0x7f));
    switch (token) {
    case IDENT_SY:
    case TYPEIDENT_SY:
    case STRCONST_SY:
        s = GetAtomString(atable, yylval.sc_ident);
        while (*s)
            lAddByte(pTok, (unsigned char) *s++);
        lAddByte(pTok, 0);
        break;
    case CFLOATCONST_SY:
    case FLOATCONST_SY:
    case FLOATHCONST_SY:
    case FLOATXCONST_SY:
        lAdd4Bytes(pTok, (unsigned char *) &yylval.sc_fval);
        break;
    case INTCONST_SY:
        lAdd4Bytes(pTok, (unsigned char *) &yylval.sc_int);
        break;
    case '(':
        lAddByte(pTok, (unsigned char)(yylval.sc_int ? 1 : 0));
    default:
        break;
    }
} // RecordToken

/*
 * RewindTokenStream() - Reset a token stream in preperation for reading.
 *
 */

void RewindTokenStream(TokenStream *pTok)
{
    if (pTok->head) {
        pTok->current = pTok->head;
        pTok->current->current = 0;
    }
} // RewindTokenStream

/*
 * ReadToken() - Read the next token from a stream.
 *
 */

int ReadToken(TokenStream *pTok)
{
    char symbol_name[MAX_SYMBOL_NAME_LEN + 1];
    char string_val[MAX_STRING_LEN + 1];
    int ltoken, len;
    char ch;

    ltoken = lReadByte(pTok);
    if (ltoken >= 0) {
        if (ltoken > 127)
            ltoken += 128;
        //ltoken = lExpandToken(ltoken);
        switch (ltoken) {
        case IDENT_SY:
        case TYPEIDENT_SY:
            len = 0;
            ch = lReadByte(pTok);
            while ((ch >= 'a' && ch <= 'z') ||
                     (ch >= 'A' && ch <= 'Z') ||
                     (ch >= '0' && ch <= '9') ||
                     ch == '_')
            {
                if (len < MAX_SYMBOL_NAME_LEN) {
                    symbol_name[len] = ch;
                    len++;
                    ch = lReadByte(pTok);
                }
            }
            symbol_name[len] = '\0';
            assert(ch == '\0');
            yylval.sc_ident = LookUpAddString(atable, symbol_name);
            return IDENT_SY;
            break;
        case STRCONST_SY:
            len = 0;
            while ((ch = lReadByte(pTok)) != 0)
                if (len < MAX_STRING_LEN)
                    string_val[len++] = ch;
            string_val[len] = 0;
            yylval.sc_ident = LookUpAddString(atable, string_val);
            break;
        case CFLOATCONST_SY:
        case FLOATCONST_SY:
        case FLOATHCONST_SY:
        case FLOATXCONST_SY:
            lRead4Bytes(pTok, (unsigned char *) &yylval.sc_fval);
            break;
        case INTCONST_SY:
            lRead4Bytes(pTok, (unsigned char *) &yylval.sc_int);
            break;
        case '(':
            yylval.sc_int = lReadByte(pTok);
            break;
        }
        return ltoken;
    }
    return EOF_SY;
} // ReadToken

typedef struct TokenInputSrc {
    InputSrc            base;
    TokenStream         *tokens;
    int                (*final)(CgStruct *);
} TokenInputSrc;

static int scan_token(TokenInputSrc *in)
{
    int token = ReadToken(in->tokens);
    int (*final)(CgStruct *);
    Cg->tokenLoc->file = Cg->currentInput->name;
    Cg->tokenLoc->line = Cg->currentInput->line;
    if (token == '\n') {
        in->base.line++;
        //printf("    end of line %d\n", tokenloc->line);
        return token;
    }
    if (token > 0) return token;
    Cg->currentInput = in->base.prev;
    final = in->final;
    free(in);
    if (final && !final(Cg)) return -1;
    return Cg->currentInput->scan(Cg->currentInput);
}

int ReadFromTokenStream(TokenStream *ts, int name, int (*final)(CgStruct *))
{
    TokenInputSrc *in = malloc(sizeof(TokenInputSrc));
    memset(in, 0, sizeof(TokenInputSrc));
    in->base.name = name;
    in->base.prev = Cg->currentInput;
    in->base.scan = (int (*)(InputSrc *))scan_token;
    in->base.line = 1;
    in->tokens = ts;
    in->final = final;
    RewindTokenStream(ts);
    Cg->currentInput = &in->base;
    return 1;
}

typedef struct UngotToken {
    InputSrc    base;
    int         token;
    YYSTYPE     lval;
} UngotToken;

static int reget_token(UngotToken *t)
{
    int token = t->token;
    yylval = t->lval;
    Cg->currentInput = t->base.prev;
    free(t);
    return token;
}

void UngetToken(int token) {
    UngotToken *t = malloc(sizeof(UngotToken));
    memset(t, 0, sizeof(UngotToken));
    t->token = token;
    t->lval = yylval;
    t->base.scan = (void *)reget_token;
    t->base.prev = Cg->currentInput;
    t->base.name = Cg->currentInput->name;
    t->base.line = Cg->currentInput->line;
    Cg->currentInput = &t->base;
}

///////////////////////////////////// Tokenize Input File: ////////////////////////////////////

#if defined(CGC_ENABLE_TOOLS)

/*
 * The library's declarations (StdlibChunk): TokenizeInput splits the tokens of stdlib.cg into
 * chunks, each a declaration, a preprocessor line, or a line of macro calls, with the newlines
 * after it, and files each under the names it declares. A function's (declared or defined), and
 * a line of _MR calls (the matrix constructors' __mrows, filed under the matrix types it names,
 * and under packed: a packed array of vectors is a matrix too), may be left out of a compilation
 * that names none of them (StdlibStream). The others are kept always: preprocessor lines (cpp
 * needs all of them), typedefs and structs, variables, anything without a name before its
 * parameters; a #define is filed under its macro, a typedef under its type, so that what they
 * read is needed only where they are.
 */

typedef struct lChunk {
    int start, size, lines, always;
    int name;                       // atom: the name before the first parameters
    int *names, numNames, maxNames; // atoms it is filed under
    int *refs, numRefs, maxRefs;    // atoms of the identifiers it reads
    int ifs;                        // #if minus #endif lines inside it
} lChunk;

static struct {
    lChunk *chunk;
    int num, max;
    int macros[64], numMacros;      // the library's #define names
    int open;                       // a declaration not ended yet
    int directive;                  // in a preprocessor line: its tokens so far, and 1
    int dirWord;                    // its first word (define, if, ...)
    int lineStart, paren, brace, prevIdent, first, macroCall;
    int braceFirst;                 // not a function: a '{' or '=' before any name
    int typeName;                   // a typedef's: the last name before '[' or ';'
} lSplit;

static int lStreamSize(TokenStream *s)
{
    TokenBlock *b;
    int n = 0;

    for (b = s->head; b; b = b->next)
        n += b->count;
    return n;
} // lStreamSize

static int lIsMacro(int atom)
{
    int i;

    for (i = 0; i < lSplit.numMacros; i++)
        if (lSplit.macros[i] == atom)
            return 1;
    return 0;
} // lIsMacro

static void lNewChunk(int start)
{
    lChunk *c;

    if (lSplit.num) {
        c = &lSplit.chunk[lSplit.num - 1];
        c->size = start - c->start;
        if (c->ifs || lSplit.paren || lSplit.brace) {
            fprintf(stderr, "tokenize: a library declaration ending in line %d is not whole "
                    "(parentheses, braces or #if lines)\n", Cg->currentInput->line);
            exit(1);
        }
    }
    if (lSplit.num == lSplit.max) {
        lSplit.max = lSplit.max ? lSplit.max * 2 : 256;
        lSplit.chunk = mem_Check((realloc)(lSplit.chunk, lSplit.max * sizeof(lChunk)));
    }
    c = &lSplit.chunk[lSplit.num++];
    memset(c, 0, sizeof(*c));
    c->start = start;
} // lNewChunk

static void lAddAtom(int **list, int *num, int *max, int atom)
{
    int i;

    for (i = 0; i < *num; i++)
        if ((*list)[i] == atom)
            return;
    if (*num == *max) {
        *max = *max ? *max * 2 : 16;
        *list = mem_Check((realloc)(*list, *max * sizeof(int)));
    }
    (*list)[(*num)++] = atom;
} // lAddAtom

static void lAddRef(lChunk *c, int atom) { lAddAtom(&c->refs, &c->numRefs, &c->maxRefs, atom); }
static void lAddName(lChunk *c, int atom) { lAddAtom(&c->names, &c->numNames, &c->maxNames, atom); }

/* float3x3, half1x4, ...: a matrix type's name */
static int lIsMatrixName(int atom)
{
    const char *s = GetAtomString(atable, atom);
    size_t n = strlen(s);

    return n > 3 && s[n - 3] >= '1' && s[n - 3] <= '4' && s[n - 2] == 'x' && s[n - 1] >= '1' &&
           s[n - 1] <= '4';
} // lIsMatrixName

/* token (its value in yylval), at byte offset of the stream, goes to the chunks */
static void lSplitToken(int token, int offset)
{
    lChunk *c;
    int ident = token == IDENT_SY ? yylval.sc_ident : 0, endDecl = 0;

    if (!lSplit.num) {
        lNewChunk(0);           // (the newlines before the first)
        lSplit.chunk[0].always = 1;
    }
    if (token == '\n') {
        lSplit.chunk[lSplit.num - 1].lines++;
        lSplit.lineStart = 1;
        lSplit.directive = 0;
        return;
    }
    if (lSplit.lineStart && token == '#') {
        if (!lSplit.open) {
            lNewChunk(offset);
            lSplit.chunk[lSplit.num - 1].always = 1;
        }
        lSplit.directive = 1;
        lSplit.lineStart = 0;
        return;
    }
    lSplit.lineStart = 0;
    c = &lSplit.chunk[lSplit.num - 1];
    if (lSplit.directive) {
        if (lSplit.directive == 1) {
            lSplit.dirWord = ident;
            if (ident && lSplit.open) {
                const char *w = GetAtomString(atable, ident);

                if (!strncmp(w, "if", 2))
                    c->ifs++;
                else if (!strcmp(w, "endif"))
                    c->ifs--;
            }
        } else if (lSplit.directive == 2 && ident && lSplit.dirWord &&
                   !strcmp(GetAtomString(atable, lSplit.dirWord), "define")) {
            if (lSplit.numMacros == sizeof(lSplit.macros) / sizeof(lSplit.macros[0])) {
                fprintf(stderr, "tokenize: too many macros\n");
                exit(1);
            }
            lSplit.macros[lSplit.numMacros++] = ident;
            if (!lSplit.open)
                lAddName(c, ident);
        }
        if (ident)
            lAddRef(c, ident);
        lSplit.directive++;
        return;
    }
    if (!lSplit.open) {
        lNewChunk(offset);
        c = &lSplit.chunk[lSplit.num - 1];
        lSplit.open = 1;
        lSplit.paren = lSplit.brace = lSplit.braceFirst = lSplit.macroCall = lSplit.typeName = 0;
        lSplit.first = ident;
    }
    if (!lSplit.paren && !lSplit.brace && !c->name && (token == '[' || token == ';') &&
        lSplit.prevIdent)
        lSplit.typeName = lSplit.prevIdent;
    if (ident)
        lAddRef(c, ident);
    switch (token) {
    case '(':
        if (!lSplit.paren && !lSplit.brace && !c->name && lSplit.prevIdent) {
            c->name = lSplit.prevIdent;
            lSplit.macroCall = c->name == lSplit.first && lIsMacro(c->name);
        }
        lSplit.paren++;
        break;
    case ')':
        lSplit.paren--;
        endDecl = lSplit.macroCall && !lSplit.paren && !lSplit.brace;
        break;
    case '{':
        if (!lSplit.brace && !c->name)
            lSplit.braceFirst = 1;
        lSplit.brace++;
        break;
    case '}':
        lSplit.brace--;
        endDecl = !lSplit.brace && !lSplit.paren && c->name && !lSplit.braceFirst;
        break;
    case ';':
        endDecl = !lSplit.paren && !lSplit.brace;
        break;
    case '=':
        if (!lSplit.paren && !lSplit.brace && !c->name)
            lSplit.braceFirst = 1;  // a variable ("uniform float3 v = float3(..)"), not a function
        break;
    }
    lSplit.prevIdent = ident;
    if (endDecl) {
        const char *f = lSplit.first ? GetAtomString(atable, lSplit.first) : "";
        int i;

        lSplit.open = 0;
        if (!strcmp(f, "typedef")) {
            c->always = 1;
            if (lSplit.typeName)
                lAddName(c, lSplit.typeName);
        } else if (lSplit.macroCall) {
            for (i = 0; i < c->numRefs; i++)
                if (lIsMatrixName(c->refs[i]))
                    lAddName(c, c->refs[i]);
            if (c->numNames)
                lAddName(c, LookUpAddString(atable, "packed"));
            else
                c->always = 1;
        } else if (!c->name || lSplit.braceFirst || !strcmp(f, "struct")) {
            c->always = 1;
        } else {
            lAddName(c, c->name);
        }
    }
} // lSplitToken

static int lNameCompare(const void *a, const void *b)
{
    return strcmp(GetAtomString(atable, *(const int *) a), GetAtomString(atable, *(const int *) b));
} // lNameCompare

static void lPrintIndex(int *n, int v)
{
    printf("%s%d,", *n % 16 ? " " : "    ", v);
    if (++*n % 16 == 0)
        printf("\n");
} // lPrintIndex

static int lFiled(const lChunk *c, int atom)
{
    int i;

    for (i = 0; i < c->numNames; i++)
        if (c->names[i] == atom)
            return 1;
    return 0;
} // lFiled

/* the chunk tables (StdlibChunk, StdlibName) of stream name, of size bytes */
static void lPrintChunks(const char *name, int size)
{
    int *names = NULL, numNames = 0, maxNames = 0, i, j, k, n;

    if (lSplit.open || !lSplit.num) {
        fprintf(stderr, "tokenize: the library ends inside a declaration\n");
        exit(1);
    }
    lNewChunk(size);            // (ends the last)
    lSplit.num--;
    // the names chunks are filed under, sorted
    for (i = 0; i < lSplit.num; i++)
        for (k = 0; k < lSplit.chunk[i].numNames; k++)
            lAddAtom(&names, &numNames, &maxNames, lSplit.chunk[i].names[k]);
    qsort(names, numNames, sizeof(int), lNameCompare);
    printf("\n// the declarations (StdlibChunk) and the names they are filed under (StdlibName)\n\n");
    printf("const unsigned short %s_refs[] = {\n", name);
    for (i = n = 0; i < lSplit.num; i++) {
        lChunk *c = &lSplit.chunk[i];
        int first = n;

        for (k = 0; k < c->numRefs; k++) {
            for (j = 0; j < numNames && names[j] != c->refs[k]; j++)
                ;
            if (j < numNames && !lFiled(c, names[j]))
                lPrintIndex(&n, j);
        }
        c->ifs = first;         // (no longer needed: now the first of its refs in the table)
        c->numRefs = n - first;
    }
    printf("%s0\n};\n", n % 16 ? " " : "    ");
    printf("const StdlibChunk %s_chunks[] = {\n", name);
    for (i = 0; i < lSplit.num; i++) {
        lChunk *c = &lSplit.chunk[i];

        printf("    { %d, %d, %d, %d, %d, %d },", c->start, c->size, c->lines,
               c->always ? (c->numNames ? 2 : 1) : 0, c->ifs, c->numRefs);
        for (k = 0; k < c->numNames; k++)
            printf("%s%s", k ? " " : " // ", GetAtomString(atable, c->names[k]));
        printf("\n");
    }
    printf("};\nconst int %s_numchunks = %d;\n", name, lSplit.num);
    printf("const unsigned short %s_namechunks[] = {\n", name);
    for (j = n = 0; j < numNames; j++)
        for (i = 0; i < lSplit.num; i++)
            if (lFiled(&lSplit.chunk[i], names[j]))
                lPrintIndex(&n, i);
    printf("%s0\n};\n", n % 16 ? " " : "    ");
    printf("const StdlibName %s_names[] = {\n", name);
    for (j = n = 0; j < numNames; j++) {
        for (i = k = 0; i < lSplit.num; i++)
            k += lFiled(&lSplit.chunk[i], names[j]);
        printf("    { \"%s\", %d, %d },\n", GetAtomString(atable, names[j]), n, k);
        n += k;
    }
    printf("};\nconst int %s_numnames = %d;\n", name, numNames);
    (free)(names);
} // lPrintChunks

void TokenizeInput(void)
{
    int ltoken, index, count;

    TokenStream *RecordedTokens = NewTokenStream(Cg->options.sourceFileName);
    while ((ltoken = Cg->currentInput->scan(Cg->currentInput)) > 0 &&
           ltoken != ERROR_SY
    ) {
        lSplitToken(ltoken, lStreamSize(RecordedTokens));
        RecordToken(RecordedTokens, ltoken);
    }

    // Debug print stuff to screen:

#if 0
    RewindTokenStream(RecordedTokens);
    ltoken = ReadToken(RecordedTokens);
    while (ltoken != EOF_SY && ltoken != ERROR_SY) {
        if (ltoken >= 127)
            printf("token = %s", GetAtomString(atable, ltoken));
        else if (ltoken >= 32) 
            printf("token = <%c>", ltoken);
        else if (ltoken == '\n')
            printf("token = <\\n>");
        else if (ltoken > 0)
            printf("token = <\\0%o>", ltoken);
        else
            printf("token = <EOF>");
        switch (ltoken) {
        case IDENT_SY:
        case TYPEIDENT_SY:
        case STRCONST_SY:
            printf(" = \"%s\"", GetAtomString(atable, yylval.sc_ident));
            break;
        case CFLOATCONST_SY:
        case FLOATCONST_SY:
        case FLOATHCONST_SY:
        case FLOATXCONST_SY:
            printf(" = %g9.6", yylval.sc_fval);
            break;
        case INTCONST_SY:
            printf(" = %d", yylval.sc_int);
            break;
        }
        printf("\n");
        ltoken = ReadToken(RecordedTokens);
    }
#endif

    // Dump file to screen as a C initialization statement:

    printf("// automatically generated from %s -- do no edit\n\n",
           Cg->options.sourceFileName);
    printf("#include <stdio.h>\n");
    printf("#include \"slglobals.h\"\n\n");
    printf("unsigned char %s_tokendata[] = {\n", RecordedTokens->name);
    RewindTokenStream(RecordedTokens);
    ltoken = lReadByte(RecordedTokens);
    index = count = 0;
    while (ltoken != EOF_SY && ltoken != ERROR_SY) {
        if (index == 0)
            printf("    ");
        printf("0x%02x,", ltoken);
        count++;
        index++;
        if (index >= 16) {
            printf("\n");
            index = 0;
        }
        ltoken = lReadByte(RecordedTokens);
    }
    if (index > 0)
        printf("\n");
    printf("};");
    printf("\n");
    printf("TokenBlock %s_blockdata = {\n", RecordedTokens->name);
    printf("    NULL, // next\n");
    printf("    0,    // current\n");
    printf("    %d, // count\n", count);
    printf("    %d, // max\n", count);
    printf("    %s_tokendata // data\n", RecordedTokens->name);
    printf("};\n");

    printf("TokenStream %s_stream = { \n", RecordedTokens->name);
    printf("    NULL, // next\n"
           "    \"%s\", // name\n", Cg->options.sourceFileName);
    printf("    &%s_blockdata, // head\n", RecordedTokens->name);
    printf("    &%s_blockdata // current\n", RecordedTokens->name);
    printf("};\n");
    lPrintChunks(RecordedTokens->name, count);

} // TokenizeInput

void DumpTokenStream(FILE *fp, TokenStream *s) {
    int token;

    if (fp == 0) fp = stdout;
    RewindTokenStream(s);
    while ((token = ReadToken(s)) > 0) {
        switch (token) {
        case IDENT_SY:
        case TYPEIDENT_SY:
            printf("%s ", GetAtomString(atable, yylval.sc_ident));
            break;
        case STRCONST_SY:
            printf("\"%s\"", GetAtomString(atable, yylval.sc_ident));
            break;
        case CFLOATCONST_SY:
        case FLOATCONST_SY:
        case FLOATHCONST_SY:
        case FLOATXCONST_SY:
            printf("%g9.6 ", yylval.sc_fval);
            break;
        case INTCONST_SY:
            printf("%d ", yylval.sc_int);
            break;
        default:
            if (token >= 127)
                printf("%s ", GetAtomString(atable, token));
            else
                printf("%c", token);
            break;
        }
    }
}
#endif // defined(CGC_ENABLE_TOOLS)

///////////////////////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////// End of tokens.c ///////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////
