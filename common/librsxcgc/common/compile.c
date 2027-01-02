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
// compile.c
//

// In a cygnus tools window in the "gen" directory, run the following command:
//
// bison parser.y --defines -output ../src/parser.c --verbose

#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "slglobals.h"
#include "unroll.h"

/*
 * OpenOutputFile()
 *
 */

int OpenOutputFile(void)
{
    if (Cg->options.outStream) {
        Cg->options.outfd = Cg->options.outStream;
        Cg->options.OutputFileOpen = 1;
    } else if (Cg->options.outputFileName) {
        Cg->options.outfd = fopen(Cg->options.outputFileName, Cg->options.BinaryOutput ? "wb" : "w");
        if (Cg->options.outfd) {
            Cg->options.OutputFileOpen = 1;
        } else {
            FatalError("Can't open output file \"%s\"", Cg->options.outputFileName);
            return 0;
        }
    } else {
        Cg->options.outfd = stdout;
        Cg->options.OutputFileOpen = 1;
    }
    if (Cg->options.BinaryOutput)
        return 1;               // no text around a binary program
    Cg->theHAL->PrintCodeHeader(Cg->options.outfd);
    fprintf(Cg->options.outfd, "%s rsx-cgc version %d.%d.%04d%s, build date %s  %s\n", Cg->theHAL->comment,
            HSL_VERSION, HSL_SUB_VERSION, HSL_SUB_SUB_VERSION, NDA_STRING, Build_Date, Build_Time);
    return 1;
} // OpenOutputFile

/*
 * OpenListFile()
 *
 */

int OpenListFile(void)
{
    if (Cg->options.listStream) {
        Cg->options.listfd = Cg->options.listStream;     // closed by the library
    } else if (Cg->options.listFileName) {
        Cg->options.listfd = fopen(Cg->options.listFileName, "w");
        if (Cg->options.listfd) {
            Cg->options.ListFileOpen = 1;
        } else {
            FatalError("Can't open listing file \"%s\"", Cg->options.listFileName);
            return 0;
        }
    } else {
        Cg->options.listfd = stdout;
    }
    if (Cg->options.ListFileOpen) {
        fprintf(Cg->options.listfd, "%s rsx-cgc version %d.%d.%04d%s, build date %s  %s\n", Cg->theHAL->comment,
                HSL_VERSION, HSL_SUB_VERSION, HSL_SUB_SUB_VERSION, NDA_STRING, Build_Date, Build_Time);
    }
    return 1;
} // OpenListFile

/*
 * CgMessageFile() - Where messages outside the listing go (bad arguments, unknown profile, the
 *         candidates of an ambiguous call): the library's message stream, else stdout.
 *
 */

FILE *CgMessageFile(void)
{
    if (Cg && Cg->funMessages)
        return Cg->funMessages;
    return Cg && Cg->options.listStream ? Cg->options.listStream : stdout;
} // CgMessageFile

/*
 * PrintOptions()
 *
 */

void PrintOptions(int argc, char **argv)
{
    int ii;

    if (argc > 1 && !Cg->options.BinaryOutput) {
        fprintf(Cg->options.outfd, "%s command line args:", Cg->theHAL->comment);
        for (ii = 1; ii < argc; ii++)
            fprintf(Cg->options.outfd, " %s", argv[ii]);
        fprintf(Cg->options.outfd, "\n");
    }
} // PrintOptions

/*
 * The #include files the program read (-MD), in the order first read, each once.
 */

static char **lDeps;
static int lNumDeps, lMaxDeps;

void AddDependency(const char *path)
{
    int i;
    size_t n;

    if (!Cg->options.DepFileName)
        return;
    for (i = 0; i < lNumDeps; i++)
        if (!strcmp(lDeps[i], path))
            return;
    if (lNumDeps == lMaxDeps) {
        char **more = mem_Check((realloc)(lDeps, (lMaxDeps ? 2 * lMaxDeps : 16) * sizeof(char *)));

        lDeps = more;
        lMaxDeps = lMaxDeps ? 2 * lMaxDeps : 16;
    }
    n = strlen(path) + 1;
    lDeps[lNumDeps] = mem_Check((malloc)(n));
    memcpy(lDeps[lNumDeps++], path, n);
} // AddDependency

/* a file name in a make rule: blanks, # and $ escaped */
static void lPrintMakeName(FILE *f, const char *name)
{
    for (; *name; name++) {
        if (*name == ' ' || *name == '\t' || *name == '#')
            fputc('\\', f);
        else if (*name == '$')
            fputc('$', f);
        fputc(*name, f);
    }
} // lPrintMakeName

/*
 * ResetDependencies() - Frees the list of included files.
 *
 */

void ResetDependencies(void)
{
    int i;

    for (i = 0; i < lNumDeps; i++)
        (free)(lDeps[i]);
    (free)(lDeps);
    lDeps = NULL;
    lNumDeps = lMaxDeps = 0;
} // ResetDependencies

/*
 * WriteDependencies() - After a compilation without errors, write the -MD file: a make rule
 *         "program: source includes...", and with -MP an empty rule for each include, so make
 *         does not stop when one is deleted. Frees the list either way.
 *
 *         Returns 0 if the file could not be written.
 */

int WriteDependencies(void)
{
    const char *name = Cg->options.DepFileName;
    FILE *f;
    int i, ok = 1;

    if (name && !Cg->errorCount) {
        if ((f = fopen(name, "w"))) {
            lPrintMakeName(f, Cg->options.outputFileName);
            fputc(':', f);
            if (Cg->options.sourceFileName) {
                fputc(' ', f);
                lPrintMakeName(f, Cg->options.sourceFileName);
            }
            for (i = 0; i < lNumDeps; i++) {
                fputs(" \\\n ", f);
                lPrintMakeName(f, lDeps[i]);
            }
            fputc('\n', f);
            for (i = 0; Cg->options.DepPhony && i < lNumDeps; i++) {
                fputc('\n', f);
                lPrintMakeName(f, lDeps[i]);
                fputs(":\n", f);
            }
            ok = !ferror(f);
            if (fclose(f))
                ok = 0;
        } else {
            ok = 0;
        }
        if (!ok)
            fprintf(CgMessageFile(), OPENSL_TAG ": cannot write dependency file \"%s\"\n", name);
    }
    ResetDependencies();
    return ok;
} // WriteDependencies

/*
 * CloseOutputFiles()
 *
 */

int CloseOutputFiles(const char *mess)
{
    if (Cg->options.OutputFileOpen) {
        if (!Cg->options.ListFileOpen && !Cg->options.BinaryOutput)
            fprintf(Cg->options.outfd, "%s %s\n", Cg->theHAL->comment, mess);
        Cg->options.OutputFileOpen = 0;
        if (fclose(Cg->options.outfd)) {
            FatalError("Error closing output file.");
            return 0;
        }
        // no program file after errors, so make does not take a program that failed to compile
        // for one that is up to date. A -MD file stays as the last good compilation wrote it:
        // it still names the includes, so make tries again when one changes (a rule file gone,
        // make would take an older program built from it, a .vpo.o, for up to date)
        if (Cg->errorCount && !Cg->options.outStream && Cg->options.outputFileName)
            remove(Cg->options.outputFileName);
    }
    if (Cg->options.ListFileOpen) {
        fprintf(Cg->options.listfd, "%s %s\n", Cg->theHAL->comment, mess);
        Cg->options.ListFileOpen = 0;
        if (fclose(Cg->options.listfd)) {
            FatalError("Error closing listing file.");
            return 0;
        }
    }
    return 1;
} // CloseOutputFiles

///////////////////////////////////////////////////////////////////////////////////////////////
/////////////////////////////////// Misc Support Functions: ///////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * HasNumericSuffix() - See if there is a numeric suffix on a string.  If so, strip it off and
 *         retrun the value as an integer.
 */

int HasNumericSuffix(const char *fStr, char *root, int size, int *suffix)
{
    int val, HasSuffix, len, scale;
    char *s, ch;

    strncpy(root, fStr, size - 1);
    len = strlen(fStr);
    if (len >= size)
        len = size - 1;
    root[len] = 0;
    val = 0;
    HasSuffix = 0;
    scale = 1;
    s = &root[len];
    while (1) {
        ch = *--s;
        if (ch >= '0' && ch <= '9' && s >= root) {
            val = val + scale*(ch - '0');
            scale *= 10;
            HasSuffix = 1;
        } else {
            break;
        }
    }
    s[1] = '\0';
    *suffix = val;
    return HasSuffix;
} // HasNumericSuffix

///////////////////////////////////////////////////////////////////////////////////////////////
//////////////////////// Analysis and Code Generation Control Functions ///////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * SetSymbolFlags() - Set the flags field for all symbols in this tree.
 *
 */

void SetSymbolFlags(Symbol *fSymb, int fVal)
{
    if (fSymb) {
        fSymb->flags = fVal;
        SetSymbolFlags(fSymb->left, fVal);
        SetSymbolFlags(fSymb->right, fVal);
    }
} // SetSymbolFlags

/*
 * SetSymbolFlagsList() - Walk a list of scopes and set the flags field for all symbols.
 *
 */

void SetSymbolFlagsList(Scope *fScope, int fVal)
{
    while (fScope) {
        SetSymbolFlags(fScope->symbols, fVal);
        fScope = fScope->next;
    }
} // SetSymbolFlagsList

///////////////////////////////////////////////////////////////////////////////////////////////
////////////////////////////////// Various Utility Functions //////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * GetNumberedAtom() - Create an atom with the given root string and a numbered suffix.
 */

int GetNumberedAtom(const char *root, int number, int digits, char ch)
{
    char str[256], *s;
    int vname, len;

    strcpy(str, root);
    len = strlen(str);
    if (ch != '\0') {
        str[len] = ch;
        len++;
    }
    s = &str[len + digits];
    *s = '\0';
    while (digits-- > 0) {
        *--s = '0' + number % 10;
        number /= 10;
    }
    vname = AddAtom(atable, str);
    return vname;
} // GetNumberedAtom

/*
 * GetVarExprName() - Return a string representation of the variable described by fExpr.
 */

int GetVarExprName(char *str, int size, expr *fExpr)
{
    const char *name;
    int len = 0, len2;

    *str = '\0';
    switch (fExpr->common.kind) {
    case SYMB_N:
        switch (fExpr->sym.op) {
        case VARIABLE_OP:
        case MEMBER_OP:
            name = GetAtomString(atable, fExpr->sym.symbol->name);
            len2 = strlen(name);
            if (len2 >= size)
                len2 = size - 1;
            len += len2;
            while (len2--)
                *str++ = *name++;
            *str = '\0';
            break;
        }
        break;
    case BINARY_N:
        // Put struct.member code here:
        break;
    }
    return len;
} // GetVarExprName

/*
 * GenerateIndexName() - Create an atom with the given root string representing the variable
 *         by fExpr and a numbered suffix for the index.
 */
int GenerateIndexName(expr *fExpr, int index)
{
    char str[256];
    int vname;

    GetVarExprName(str, 256, fExpr);
    vname = GetNumberedAtom(str, index, 1, '$');
    return vname;
} // GenerateIndexeName

/*
 * ConcatStmts() - Concatenate two lists of statements.
 *
 */

stmt *ConcatStmts(stmt *first, stmt *last)
{
    stmt *lStmt;

    if (first) {
        if (last) {
            lStmt = first;
            while (lStmt->commonst.next)
                lStmt = lStmt->commonst.next;
            lStmt->commonst.next = last;
        }
        return first;
    } else {
        return last;
    }
} // ConcatStmts

/*
 * AppendStatements() - Append a list of statements to the end of another list.
 *
 */

void AppendStatements(StmtList *fStatements, stmt *fStmt)
{
    if (fStmt) {
        if (fStatements->first) {
            fStatements->last->commonst.next = fStmt;
        } else {
            fStatements->first = fStmt;
        }
        while (fStmt->commonst.next)
            fStmt = fStmt->commonst.next;
        fStatements->last = fStmt;
    }
} // AppendStatements

///////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////// Expression Functions ////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * GenSymb() - Create a node that references a symbol.
 *
 */

expr *GenSymb(Symbol *fSymb)
{
    expr *lExpr;

    lExpr = (expr *) NewSymbNode(VARIABLE_OP, fSymb);
    return lExpr;
} // GenSymb

/*
 * GenMember() - Create a node that references a member of a struct or connector.
 *
 */

expr *GenMember(Symbol *fSymb)
{
    expr *lExpr;

    lExpr = (expr *) NewSymbNode(MEMBER_OP, fSymb);
    return lExpr;
} // GenMember

/*
 * GenMemberSelector() - Create a node that references a member of a struct or connector.
 *
 */

expr *GenMemberSelector(expr *sExpr, expr *mExpr)
{
    expr *lExpr;

    lExpr = (expr *) NewBinopNode(MEMBER_SELECTOR_OP, sExpr, mExpr);
    lExpr->common.type = mExpr->common.type;
    return lExpr;
} // GenMemberSelector

/*
 * GenMemberReference() - Build an expression to reference a member of a struct.
 *
 */

expr *GenMemberReference(expr *sExpr, Symbol *mSymb)
{
    expr *lExpr, *mExpr;

   // sExpr = (expr *) NewSymbNode(VARIABLE_OP, sSymb);
    mExpr = (expr *) NewSymbNode(MEMBER_OP, mSymb);
    lExpr = (expr *) NewBinopNode(MEMBER_SELECTOR_OP, sExpr, mExpr);
    lExpr->common.type = mExpr->common.type;
    lExpr->common.IsLValue = 1;
    lExpr->common.IsConst = (GetQualifiers(lExpr->common.type) & TYPE_QUALIFIER_CONST) != 0;
    return lExpr;
} // GenMemberReference

/*
 * GenVecIndex() - Create a vector index node.
 *
 */

expr *GenVecIndex(expr *vexpr, expr *xexpr, int base, int len, int len2)
{
    expr *lExpr;

    lExpr = (expr *) NewBinopNode(ARRAY_INDEX_OP, vexpr, xexpr);
    lExpr->bin.type = GetStandardType(base, 0, 0);
    return lExpr;
} // GenVecIndex

/*
 * GenMatIndex() - Create a matrix index node.
 *
 */

expr *GenMatIndex(expr *mExpr, expr *xexpr, int base, int len, int len2)
{
    expr *lExpr;

    lExpr = (expr *) NewBinopNode(ARRAY_INDEX_OP, mExpr, xexpr);
    lExpr->bin.type = GetStandardType(base, len, 0);
    return lExpr;
} // GenMatIndex

/*
 * GenBoolConst() - Create a Boolean constant node.
 *
 */

expr *GenBoolConst(int fval)
{
    expr *lExpr;

    lExpr = (expr *) NewBConstNode(BCONST_OP, fval, TYPE_BASE_BOOLEAN);
    return lExpr;
} // GenBoolConst

/*
 * GenIntConst() - Create an integer constant node.
 *
 */

expr *GenIntConst(int fval)
{
    expr *lExpr;

    lExpr = (expr *) NewIConstNode(ICONST_OP, fval, TYPE_BASE_INT);
    return lExpr;
} // GenIntConst

/*
 * GenFConstV() - Create a vector floating point constant node.
 *
 */

expr *GenFConstV(float *fval, int len, int base)
{
    expr *lExpr;

    lExpr = (expr *) NewFConstNodeV(FCONST_V_OP, fval, len, base);
    return lExpr;
} // GenFConstV

/*
 * GenBoolNot() - Create a Boolean NOT.
 *
 */

expr *GenBoolNot(expr *fExpr)
{
    expr *lExpr;
    int lsubop;

    lsubop = SUBOP__(TYPE_BASE_BOOLEAN);
    lExpr = (expr *) NewUnopSubNode(BNOT_OP, lsubop, fExpr);
    lExpr->un.type = BooleanType;
    return lExpr;
} // GenBoolNot

/*
 * GenBoolAssign() - Create a Boolean assignment.
 *
 */

expr *GenBoolAssign(expr *fVar, expr *fExpr)
{
    expr *lExpr;
    int lsubop;

    lsubop = SUBOP__(TYPE_BASE_BOOLEAN);
    lExpr = (expr *) NewBinopSubNode(ASSIGN_OP, lsubop, fVar, fExpr);
    lExpr->bin.type = BooleanType;
    return lExpr;
} // GenBoolAssign

/*
 * GenSAssign() - Create a scalar assignment.
 *
 */

expr *GenSAssign(expr *fVar, expr *fExpr, int base)
{
    expr *lExpr;
    int lsubop;

    lsubop = SUBOP_S(base);
    lExpr = (expr *) NewBinopSubNode(ASSIGN_OP, lsubop, fVar, fExpr);
    lExpr->bin.type = GetStandardType(base, 0, 0);
    return lExpr;
} // GenSAssign

/*
 * GenVAssign() - Create a vector assignment.
 *
 */

expr *GenVAssign(expr *fVar, expr *fExpr, int base, int len)
{
    expr *lExpr;
    int lsubop;

    lsubop = SUBOP_V(len, base);
    lExpr = (expr *) NewBinopSubNode(ASSIGN_V_OP, lsubop, fVar, fExpr);
    lExpr->bin.type = GetStandardType(base, len, 0);
    return lExpr;
} // GenCondSVAssign

/*
 * GenMAssign() - Create a matrix assignment.
 *
 */

expr *GenMAssign(expr *fVar, expr *fExpr, int base, int len, int len2)
{
    expr *lExpr;

    lExpr = (expr *) NewBinopNode(ASSIGN_GEN_OP, fVar, fExpr);
    lExpr->bin.type = GetStandardType(base, len, len2);
    return lExpr;
} // GenMAssign

/*
 * GenCondSAssign() - Create a scalar conditional assignment.
 *
 */

expr *GenCondSAssign(expr *fVar, expr *fCond, expr *fExpr, int base)
{
    expr *lExpr;
    int lsubop;

    lsubop = SUBOP_S(base);
    lExpr = (expr *) NewTriopSubNode(ASSIGN_COND_OP, lsubop, fVar, fCond, fExpr);
    lExpr->tri.type = GetStandardType(base, 0, 0);
    return lExpr;
} // GenCondSAssign

/*
 * GenCondSVAssign() - Create a vector conditional assignment with a scalar Boolean argument.
 *
 */

expr *GenCondSVAssign(expr *fVar, expr *fCond, expr *fExpr, int base, int len)
{
    expr *lExpr;
    int lsubop;

    lsubop = SUBOP_SV(len, base);
    lExpr = (expr *) NewTriopSubNode(ASSIGN_COND_SV_OP, lsubop, fVar, fCond, fExpr);
    lExpr->tri.type = GetStandardType(base, len, 0);
    return lExpr;
} // GenCondSVAssign

/*
 * GenCondVAssign() - Create a vector conditional assignment with a vector Boolean argument.
 *
 */

expr *GenCondVAssign(expr *fVar, expr *fCond, expr *fExpr, int base, int len)
{
    expr *lExpr;
    int lsubop;

    lsubop = SUBOP_V(len, base);
    lExpr = (expr *) NewTriopSubNode(ASSIGN_COND_V_OP, lsubop, fVar, fCond, fExpr);
    lExpr->tri.type = GetStandardType(base, len, 0);
    return lExpr;
} // GenCondVAssign

/*
 * GenCondGenAssign() - Create a geeral conditional assignment.
 *
 */

expr *GenCondGenAssign(expr *fVar, expr *fCond, expr *fExpr)
{
    expr *lExpr;
    int lsubop;

    lsubop = 0;
    lExpr = (expr *) NewTriopSubNode(ASSIGN_COND_GEN_OP, lsubop, fVar, fCond, fExpr);
    lExpr->tri.type = fVar->common.type;
    return lExpr;
} // GenCondGenAssign

/*
 * GenBoolAnd() - Create a Boolean &&.
 *
 */

expr *GenBoolAnd(expr *aExpr, expr *bExpr)
{
    expr *lExpr;
    int lsubop;

    lsubop = SUBOP__(TYPE_BASE_BOOLEAN);
    lExpr = (expr *) NewBinopSubNode(BAND_OP, lsubop, aExpr, bExpr);
    lExpr->bin.type = BooleanType;
    return lExpr;
} // GenBoolAnd

/*
 * GenBoolAndVec() - Create a Boolean Vector &&.
 *
 */

expr *GenBoolAndVec(expr *aExpr, expr *bExpr, int len)
{
    expr *lExpr;
    int lsubop;

    lsubop = SUBOP_V(len, TYPE_BASE_BOOLEAN);
    lExpr = (expr *) NewBinopSubNode(BAND_V_OP, lsubop, aExpr, bExpr);
    lExpr->bin.type = GetStandardType(TYPE_BASE_BOOLEAN, len, 0);
    return lExpr;
} // GenBoolAndVec

/*
 * GenBoolSmear() - Smear a Boolean Vector @xxxx.
 *
 */

expr *GenBoolSmear(expr *fExpr, int len)
{
    expr *lExpr;
    int lsubop, mask;

    mask = (0 << 6) | (0 << 4) | (0 << 2) | 0;
    lsubop = SUBOP_Z(mask, len, 0, TYPE_BASE_BOOLEAN);
    lExpr = (expr *) NewUnopSubNode(SWIZZLE_Z_OP, lsubop, fExpr);
    lExpr->bin.type = GetStandardType(TYPE_BASE_BOOLEAN, len, 0);
    return lExpr;
} // GenBoolSmear

/*
 * GenExprList() - Add a node to an expression list.
 *
 */

expr *GenExprList(expr *fExpr, expr *nExpr, Type *ftype)
{
    expr *lExpr, *tExpr;

    lExpr = (expr *) NewBinopNode(EXPR_LIST_OP, nExpr, NULL);
    lExpr->common.type = ftype;
    if (fExpr) {
        tExpr = fExpr;
        while (tExpr->bin.right)
            tExpr = tExpr->bin.right;
        tExpr->bin.right = lExpr;
    } else {
        fExpr = lExpr;
    }
    return fExpr;
} // GenExprList

/*
 * GenVecMult() - Create a Vector Multiply
 *
 */

expr *GenVecMult(expr *aExpr, expr *bExpr, int base, int len)
{
    expr *lExpr;
    int lsubop;

    lsubop = SUBOP_V(len, base);
    lExpr = (expr *) NewBinopSubNode(MUL_V_OP, lsubop, aExpr, bExpr);
    lExpr->bin.type = GetStandardType(base, len, 0);
    return lExpr;
} // GenVecMult

/*
 * GenScaleVecMult() - Create a smeared Scalar-Vector Multiply
 *
 */

expr *GenScaleVecMult(expr *aExpr, expr *bExpr, int base, int len)
{
    expr *lExpr;
    int lsubop;

    lsubop = SUBOP_V(len, base);
    lExpr = (expr *) NewBinopSubNode(MUL_VS_OP, lsubop, aExpr, bExpr);
    lExpr->bin.type = GetStandardType(base, len, 0);
    return lExpr;
} // GenScaleVecMult

/*
 * GenVecAdd() - Create a Vector Addition
 *
 */

expr *GenVecAdd(expr *aExpr, expr *bExpr, int base, int len)
{
    expr *lExpr;
    int lsubop;

    lsubop = SUBOP_V(len, base);
    lExpr = (expr *) NewBinopSubNode(ADD_V_OP, lsubop, aExpr, bExpr);
    lExpr->bin.type = GetStandardType(base, len, 0);
    return lExpr;
} // GenVecAdd

/*
 * GenConvertVectorSize() - Convert a vector to another length, or to a scalar if newlen is 1.
 *        Return original expression if no conversion needed.
 */

expr *GenConvertVectorLength(expr *fExpr, int base, int len, int newlen)
{
    int mask, ii;
    expr *lExpr;

    if (newlen != len) {
        for (ii = mask = 0; ii < newlen; ii++) {
            if (ii < len) {
                mask |= ii << (ii*2);
            } else {
                mask |= len - 1; // Use last component if source shorter than dest
            }
        }
        if (newlen == 1)
            newlen = 0; // I.e. scalar, not array[1]
        lExpr = (expr *) NewUnopSubNode(SWIZZLE_Z_OP, SUBOP_Z(mask, newlen, len, base), fExpr);
        lExpr->un.type = GetStandardType(base, newlen, 0);
    } else {
        lExpr = fExpr;
    }
    return lExpr;
} // GenConvertVectorLength

///////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////// Duplicate Functions /////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * DuplicateNode() - Duplicate a node.
 *
 */

expr *DuplicateNode(expr *fExpr, void *arg1, int arg2)
{
    expr *lExpr;

    if (fExpr) {
        switch (fExpr->common.kind) {
        case SYMB_N:
            lExpr = (expr *) DupSymbNode(&fExpr->sym);
            break;
        case CONST_N:
            lExpr = (expr *) DupConstNode(&fExpr->co);
            break;
        case UNARY_N:
            lExpr = (expr *) DupUnaryNode(&fExpr->un);
            break;
        case BINARY_N:
            lExpr = (expr *) DupBinaryNode(&fExpr->bin);
            break;
        case TRINARY_N:
            lExpr = (expr *) DupTrinaryNode(&fExpr->tri);
            break;
        default:
            assert(!"bad kind to DuplicateNode()");
            lExpr = fExpr;
            break;
        }
    } else {
        lExpr = NULL;
    }
    return lExpr;
} // DuplicateNode

/*
 * DupExpr() - Duplicate an expression tree.
 *
 */

expr *DupExpr(expr *fExpr)
{
    return PreApplyToNodes(DuplicateNode, fExpr, NULL, 0);
} // DupExpr

/*
 * DuplicateStatement() - Duplicate a statement.
 *
 */

stmt *DuplicateStatement(stmt *fStmt, void *arg1, int arg2)
{
    stmt *lStmt;

    if (fStmt) {
        switch (fStmt->commonst.kind) {
        case EXPR_STMT:
            lStmt = (stmt *) NewExprStmt(&fStmt->commonst.loc, fStmt->exprst.exp);
            break;
        case IF_STMT:
            lStmt = (stmt *) NewIfStmt(&fStmt->commonst.loc, fStmt->ifst.cond,
                                fStmt->ifst.thenstmt, fStmt->ifst.elsestmt);
            break;
        case WHILE_STMT:
        case DO_STMT:
            lStmt = (stmt *) NewWhileStmt(&fStmt->commonst.loc, fStmt->whilest.kind,
                                fStmt->whilest.cond, fStmt->whilest.body);
            break;
        case FOR_STMT:
            lStmt = (stmt *) NewForStmt(&fStmt->commonst.loc, fStmt->forst.init,
                                fStmt->forst.cond, fStmt->forst.step, fStmt->forst.body);
            break;
        case BLOCK_STMT:
            lStmt = (stmt *) NewBlockStmt(&fStmt->commonst.loc, fStmt->blockst.body);
            break;
        case RETURN_STMT:
            lStmt = (stmt *) NewReturnStmt(&fStmt->commonst.loc, NULL, fStmt->exprst.exp);
            break;
        case DISCARD_STMT:
            lStmt = (stmt *) NewDiscardStmt(&fStmt->commonst.loc, fStmt->discardst.cond);
            break;
        case COMMENT_STMT:
            lStmt = (stmt *) NewCommentStmt(&fStmt->commonst.loc,
                                            GetAtomString(atable, fStmt->commentst.str));
            break;
        case BREAK_STMT:
        case CONTINUE_STMT:
            lStmt = NewJumpStmt(&fStmt->commonst.loc, fStmt->commonst.kind);
            break;
        default:
            lStmt = fStmt;
            assert(!"DuplicateStatement() - not yet finished");
            break;
        }
        PreApplyToExpressions(DuplicateNode, lStmt, arg1, arg2);
    } else {
        lStmt = NULL;
    }
    return lStmt;
} // DuplicateStatement

///////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////// Named Constant Substitution /////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * ConvertNamedConstantsExpr() - Replace references to names constants with a const node.
 *
 */

expr *ConvertNamedConstantsExpr(expr *fExpr, void *arg1, int arg2)
{
    Symbol *lSymb;
    Type *lType;
    expr *lExpr;
    int base;

    lExpr = fExpr;
    if (fExpr) {
        switch (fExpr->common.kind) {
        case SYMB_N:

            // The only named constants are "true" and "false":

            lSymb = fExpr->sym.symbol;
            lType = lSymb->type;
            if (lSymb->kind == CONSTANT_S) {
                if (IsScalar(lType)) {
                    base = GetBase(lType);
                    switch (base) {
                    case TYPE_BASE_BOOLEAN:
                        lExpr = (expr *) NewBConstNode(BCONST_OP, lSymb->details.con.value,
                                                       TYPE_BASE_BOOLEAN);
                        break;
                    }
                }
            }
            break;
        case CONST_N:
        case UNARY_N:
        case BINARY_N:
        case TRINARY_N:
            break;
        default:
            FatalError("bad kind to ConvertNamedConstantsExpr()");
            break;
        }
    } else {
        lExpr = NULL;
    }
    return lExpr;
} // ConvertNamedConstantsExpr

///////////////////////////////////////////////////////////////////////////////////////////////
//////////////////////////////////// Remove Empty Statements //////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * RemoveEmptyStatementsStmt() - Expand inline function calls in a statement.
 *
 */

stmt *RemoveEmptyStatementsStmt(stmt *fStmt, void *arg1, int arg2)
{
    if (fStmt->commonst.kind == EXPR_STMT) {
        if (!fStmt->exprst.exp)
            fStmt = NULL;
    }
    return fStmt;
} // RemoveEmptyStatementsStmt

///////////////////////////////////////////////////////////////////////////////////////////////
//////////////////////////////////// Remove Empty Statements //////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

typedef struct DebugFunctionData_Rec {
    Symbol *color;
    Symbol *flag;
    Symbol *outConnector;
    Symbol *COLSymb;
} DebugFunctionData;

/*
 * ConvertDebugCallsStmt() - Expand inline function calls in a statement.
 *
 */

stmt *ConvertDebugCallsStmt(stmt *fStmt, void *arg1, int arg2)
{
    DebugFunctionData *lDebugData = (DebugFunctionData *) arg1;
    expr *eExpr, *sExpr, *lExpr, *mExpr, *bExpr, *rExpr;
    stmt *lStmt, *mStmt;
    Symbol *lSymb;

    if (fStmt->commonst.kind == EXPR_STMT) {

        // Look for a call to "debug(float4)":

        eExpr = fStmt->exprst.exp;
        if (eExpr && eExpr->common.kind == BINARY_N && eExpr->bin.op == FUN_BUILTIN_OP) {
            sExpr = eExpr->bin.left;
            if (sExpr->common.kind == SYMB_N) {
                lSymb = sExpr->sym.symbol;
#define BUILTIN_GROUP_NV30FP_DBG     0
                if (lSymb->details.fun.group == BUILTIN_GROUP_NV30FP_DBG &&
                    lSymb->details.fun.index == 0x444)
                {
                    if (arg2) {

                        // Turn: "debug(arg);" statements into:
                        //
                        //     $debug-color@@(!$debug-set) = arg;
                        //     $debug-set = true;

                        rExpr = eExpr->bin.right->bin.left;
                        mExpr = GenSymb(lDebugData->flag);
                        mExpr = GenBoolNot(mExpr);
                        lExpr = GenSymb(lDebugData->color);
                        lExpr = GenCondSVAssign(lExpr, mExpr, rExpr, TYPE_BASE_FLOAT, 4);
                        lStmt = (stmt *) NewExprStmt(Cg->pLastSourceLoc, lExpr);
                        lExpr = GenSymb(lDebugData->flag);
                        rExpr = GenBoolConst(1);
                        lExpr = GenBoolAssign(lExpr, rExpr);
                        mStmt = (stmt *) NewExprStmt(Cg->pLastSourceLoc, lExpr);
                        lStmt->commonst.next = mStmt;
                        fStmt = lStmt;
                    } else {

                        // Eliminate: "debug(arg);" statements:

                        fStmt = NULL;
                    }
                }
            }
        }
    } else if (arg2 && fStmt->commonst.kind == RETURN_STMT) {
        rExpr = GenSymb(lDebugData->color);
        mExpr = GenSymb(lDebugData->flag);
        lExpr = GenSymb(lDebugData->outConnector);
        bExpr = GenMember(lDebugData->COLSymb);
        lExpr = GenMemberSelector(lExpr, bExpr);
        lExpr = GenCondSVAssign(lExpr, mExpr, rExpr, TYPE_BASE_FLOAT, 4);
        lStmt = (stmt *) NewExprStmt(Cg->pLastSourceLoc, lExpr);
        lStmt->commonst.next = fStmt;
        fStmt = lStmt;
    }
    return fStmt;
} // ConvertDebugCallsStmt

/*
 * CheckIndexExpr() - An index known at compile time (loops are unrolled) must be one of the
 *         array's elements.
 */

static expr *CheckIndexExpr(expr *fExpr, void *arg1, int arg2)
{
    Type *lType;
    int index;

    if (fExpr->common.kind == BINARY_N && fExpr->bin.op == ARRAY_INDEX_OP) {
        lType = fExpr->bin.left->common.type;
        if (IsCategory(lType, TYPE_CATEGORY_ARRAY) && !IsUnsizedArray(lType) &&
            GetConstantInt(fExpr->bin.right, &index) && (index < 0 || index >= lType->arr.numels))
            SemanticError(Cg->pLastSourceLoc, ERROR___INDEX_OUT_OF_BOUNDS);
    }
    return fExpr;
} // CheckIndexExpr

/*
 * ConvertDebugCalls() - Convert calls to debug to either assignments to global variables, or
 *         delete them, depending on the value of DebugFlag.  Also defines global variables.
 *
 */

stmt *ConvertDebugCalls(SourceLoc *loc, Scope *fScope, stmt *fStmt, int DebugFlag)
{
    Symbol *debugColor, *debugSet;
    DebugFunctionData debugData;
    expr *lExpr, *rExpr;
    stmt *lStmt, *rStmt;
    StmtList lStatements;
    Type *lType;
    int vname, COLname;
    float fdata[4];

    rStmt = fStmt;
    if (DebugFlag) {
        lStatements.first = lStatements.last = NULL;
        //outputSymb = fScope->outConnector;

        // 1) Define global vars used by "-debug" mode:
        //
        //     float $debug-color[4];
        //     bool  $debug-set = 0.0f;

        vname = AddAtom(atable, "$debug-color");
        lType = GetStandardType(TYPE_BASE_FLOAT, 4, 0);
        debugColor = DefineVar(loc, fScope, vname, lType);
        vname = AddAtom(atable, "$debug-set");
        debugSet = DefineVar(loc, fScope, vname, BooleanType);
        lExpr = GenSymb(debugSet);
        rExpr = GenBoolConst(0);
        lExpr = GenBoolAssign(lExpr, rExpr);
        lStmt = (stmt *) NewExprStmt(loc, lExpr);
        AppendStatements(&lStatements, lStmt);

        // 1A) Must initialize $debug-color to something or else the code generator
        //     gets all bent out of shape:
        //
        //     $debug-color = { 0.0f, 0.0f, 0.0f, .0f };

        fdata[0] = fdata[1] = fdata[2] = fdata[3] = 0.0f;
        rExpr = GenFConstV(fdata, 4, TYPE_BASE_FLOAT);
        lExpr = GenSymb(debugColor);
        lExpr = GenVAssign(lExpr, rExpr, TYPE_BASE_FLOAT, 4);
        lStmt = (stmt *) NewExprStmt(loc, lExpr);
        AppendStatements(&lStatements, lStmt);

        // 2) Expand calls to "debug(float4);" into the following code:
        //
        //     $debug-color@@(!$debug-set) = float4;
        //     $debug-set = true;

        debugData.color = debugColor;
        debugData.flag = debugSet;
        debugData.outConnector = Cg->theHAL->varyingOut;
        assert(debugData.outConnector);
        COLname = AddAtom(atable, "COL");
        lType = debugData.outConnector->type;
        assert(IsCategory(lType, TYPE_CATEGORY_CONNECTOR));
        debugData.COLSymb = LookUpLocalSymbol(lType->str.members, COLname);

        // 3) And add the following statement to the end of the program (i.e. before each
        //    "return" statement):
        //
        //     output.COL@@($debug-set) = $debug-color;

        lStmt = PostApplyToStatements(ConvertDebugCallsStmt, fStmt, &debugData, 1);
        AppendStatements(&lStatements, lStmt);

        rStmt = lStatements.first;
    } else {
        rStmt = PostApplyToStatements(ConvertDebugCallsStmt, fStmt, NULL, 0);
    }
    return rStmt;
} // ConvertDebugCalls

///////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////// Flatten Chained Assignment Statements ///////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

int IsAssignSVOp(expr *fExpr)
{
    int lop;

    if (fExpr) {
        if (fExpr->common.kind == BINARY_N) {
            lop = fExpr->bin.op;
            if (lop == ASSIGN_OP || lop == ASSIGN_V_OP || lop == ASSIGN_GEN_OP ||
                lop == ASSIGN_MASKED_KV_OP)
            {
                return 1;
            }
        }
    }
    return 0;
} // IsAssignSVOp

int IsAssignCondSVOp(expr *fExpr)
{
    int lop;

    if (fExpr) {
        if (fExpr->common.kind == TRINARY_N) {
            lop = fExpr->tri.op;
            if (lop == ASSIGN_COND_OP || lop == ASSIGN_COND_V_OP || lop == ASSIGN_COND_SV_OP ||
                lop == ASSIGN_COND_GEN_OP)
            {
                return 1;
            }
        }
    }
    return 0;
} // IsAssignCondSVOp

int IsCastOp(expr *fExpr)
{
    int lop;

    if (fExpr) {
        if (fExpr->common.kind == UNARY_N) {
            lop = fExpr->un.op;
            if (lop == CAST_CS_OP || lop == CAST_CV_OP || lop == CAST_CM_OP)
            {
                return 1;
            }
        }
    }
    return 0;
} // IsCastOp

/*
 * NewTmp() - Return a symbol expression for a temp symbol that can
 * hold the value of fExpr.
 *
 */

symb *NewTmp(const expr *fExpr)
{
    Symbol *tmpSym;
    Type *tmpType = DupType(fExpr->common.type);
    tmpType->co.properties &= ~(TYPE_DOMAIN_MASK | TYPE_QUALIFIER_MASK);
    tmpSym = UniqueSymbol(CurrentScope, tmpType, VARIABLE_S);
    return NewSymbNode(VARIABLE_OP, tmpSym);
} // NewTmp

/*
 * FlattenChainedAssignmentsStmt() - Transform chained assignments into multiple simple
 *         assignments.
 *
 *  float3 A, C;  half B;
 *
 *  Simle case:
 *
 *  A = B = C;    (which is equivanemt to:)     A = (float) ( B = (half) C ) ;
 *
 *      =                        =               =
 *    /   \                    /   \           /   \
 *  A      (f)     >>-->>     B     (h)      A      (f)
 *            \                        \               \
 *              =                        C               B'
 *            /   \
 *          B      (h)
 *                    \
 *                      C
 *
 *  where B' is a duplicate of B.
 *
 *  If B contains any function calls, they must be hoisted prior to this step.
 *  
 */

stmt *FlattenChainedAssignmentsStmt(stmt *fStmt, void *arg1, int arg2)
{
    stmt *bStmt, *rStmt;
    expr *assigna, *assignb;
    expr *pb, **ppassignb;

    if (fStmt->commonst.kind == EXPR_STMT) {
        rStmt = fStmt;
        assigna = fStmt->exprst.exp;
        while (1) {
            if (IsAssignSVOp(assigna)) {
                ppassignb = &assigna->bin.right;
            } else if (IsAssignCondSVOp(assigna)) {
                ppassignb = &assigna->tri.arg3;
            } else {
                break;
            }
            // Traverse list of type casts, if any:
            while (IsCastOp(*ppassignb))
                ppassignb = &((**ppassignb).un.arg);
            if (IsAssignSVOp(*ppassignb)) {
                pb = (**ppassignb).bin.left;
            } else if (IsAssignCondSVOp(*ppassignb)) {
                pb = (**ppassignb).tri.arg1;
            } else {
                break;
            }
            assignb = *ppassignb;
            bStmt = (stmt *) NewExprStmt(&fStmt->commonst.loc, assignb);
            *ppassignb = PreApplyToNodes(DuplicateNode, pb, arg1, arg2);
            bStmt->commonst.next = rStmt;
            rStmt = bStmt;
            assigna = assignb;
        }
    } else {
        rStmt = fStmt;
    }
    return rStmt;
} // FlattenChainedAssignmentsStmt

/*
 * PutIndexEpxrsInTemps() - Puts all array indicies in temps and
 * builds a comma list of assignments of the indices to the
 * temporaries.
 *
 * A[e1]...[eN] -> t1 = e1, ..., tN = eN : A[t1]...[tN]
 */
expr *PutIndexEpxrsInTemps(expr *fExpr)
{
    expr *assignments = NULL;
    expr *assign;
    expr *tmp;
    
    assert(IsArrayIndex(fExpr));
    if (IsArrayIndex(fExpr->bin.left))
        assignments = PutIndexEpxrsInTemps(fExpr->bin.left);

    // a constant or a variable is the same index twice: no temporary ("a[1] *= 2" keeps a
    // constant index, which a fragment program needs: it has no index register)
    if (fExpr->bin.right->common.kind == CONST_N ||
        (fExpr->bin.right->common.kind == SYMB_N && fExpr->bin.right->sym.op == VARIABLE_OP))
        return assignments;

    tmp = (expr *) NewTmp(fExpr->bin.right);
    assign = NewSimpleAssignment(Cg->pLastSourceLoc, DupNode(tmp), fExpr->bin.right, 0);

    if (!assignments)
        assignments = assign;
    else
        assignments = (expr *) NewBinopNode(COMMA_OP, assignments, assign);

    if (IsArrayIndex(fExpr->bin.right))
        assignments = (expr *) NewBinopNode(COMMA_OP, assignments,
                                            PutIndexEpxrsInTemps(fExpr->bin.right));

    fExpr->bin.right = tmp;
    return assignments;
} // PutIndexEpxrsInTemps

///////////////////////////////////////////////////////////////////////////////////////////////
/////////////////////////// Expand Increment/Decrement Expressions ////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * ExpandIncDecExpr() - Expand increment/decrement operations.
 *
 * Pre increment/decrement is the simple case:
 *
 *   ++A -> A += 1
 *
 * Post increment/decrement is a little more tricky:
 *
 *   If A is simple (i.e. not an array reference):
 *
 *     A++ -> tmp = A, A += 1, tmp
 *
 *   If A is an array reference:
 *
 *     A[i1]...[iN]++ ->
 *       tmpi1 = i1, ..., tmpiN = iN, tmpv = A[tmpi1]...[tmpiN],
 *       A[tmpi1]...[tmpiN] += 1, tmpv
 *
 */

expr *ExpandIncDecExpr(expr *fExpr, void *arg1, int arg2)
{
    int pre = 0;
    int newop = -1;
    expr *oneExpr;
    expr *result = NULL;

    if (fExpr->common.kind == UNARY_N) {
        switch (fExpr->un.op) {
        case PREDEC_OP:
            pre = 1;
        case POSTDEC_OP:
            newop = ASSIGNMINUS_OP;
            break;
        case PREINC_OP:
            pre = 1;
        case POSTINC_OP:
            newop = ASSIGNPLUS_OP;
            break;
        }
    }

    if (newop == -1)
        return fExpr;

    oneExpr = (expr *) NewIConstNode(ICONST_OP, 1, TYPE_BASE_INT); 
    
    if (pre)
        result = (expr *) NewBinopNode(newop, fExpr->un.arg, oneExpr);
    else {
        expr *idxAssigns = IsArrayIndex(fExpr->un.arg)
            ? PutIndexEpxrsInTemps(fExpr->un.arg) : NULL;
        expr *tmp = (expr *) NewTmp(fExpr->un.arg);
        expr *tmpAssign = NewSimpleAssignment(Cg->pLastSourceLoc, tmp, fExpr->un.arg, 0);
        expr *incdec = (expr *) NewBinopNode(newop, DupNode(fExpr->un.arg), oneExpr);
        expr *rval = DupNode(tmp);
        result = (expr *) NewBinopNode(COMMA_OP, incdec, rval);
        result = (expr *) NewBinopNode(COMMA_OP, tmpAssign, result);
        if (idxAssigns)
            result = (expr *) NewBinopNode(COMMA_OP, idxAssigns, result);
    }
    result->common.type = fExpr->un.arg->common.type;

    return result;

} // ExpandIncDecExpr

///////////////////////////////////////////////////////////////////////////////////////////////
/////////////////////////// Expand Compound Assignment Expressions ////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * ExpandCompoundAssignmentExpr() - Transform compound assignments
 * into simple assignments.
 *
 * If A is simple (i.e. not an array reference):
 *
 *   A op= B -> A = A op B
 *
 * If A is an array reference:
 *
 *   A[e1]...[eN] op= B ->
 *     tmp1 = e1, ..., tmpN = eN, A[tmp1]...[tmpN] = A[tmp1]...[tmpN] op B
 *  
 */

expr *ExpandCompoundAssignmentExpr(expr *fExpr, void *arg1, int arg2)
{
    int newop = -1;
    int opname = 0;
    int intOnly = 0;
    expr *lexpr, *rExpr;
    expr *result = NULL;
    expr *idxAssigns = NULL;

    if (fExpr->common.kind == BINARY_N) {
        switch (fExpr->bin.op) {
        case ASSIGNMINUS_OP:
            newop = SUB_OP;
            opname = '-';
            break;
        case ASSIGNMOD_OP:
            newop = MOD_OP;
            opname = '%';
            intOnly = 1;
            break;
        case ASSIGNPLUS_OP:
            newop = ADD_OP;
            opname = '+';
            break;
        case ASSIGNSLASH_OP:
            newop = DIV_OP;
            opname = '/';
            break;
        case ASSIGNSTAR_OP:
            newop = MUL_OP;
            opname = '*';
            break;
        }
    }

    if (newop == -1)
        return fExpr;

    lexpr = fExpr->bin.left;
    rExpr = fExpr->bin.right;

    if (IsArrayIndex(lexpr))
        idxAssigns = PutIndexEpxrsInTemps(lexpr);
    
    result = NewBinaryOperator(Cg->pLastSourceLoc, newop, opname, lexpr, rExpr, intOnly);
    result = NewSimpleAssignment(Cg->pLastSourceLoc, DupNode(lexpr), result, 0);
    if (idxAssigns)
        result = (expr *) NewBinopNode(COMMA_OP, idxAssigns, result);
    result->common.type = lexpr->common.type;

    return result;
} // ExpandCompoundAssignmentExpr

///////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////// Flatten Chained Assignment Statements ///////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * ExpandAssignmentValuesStmt() - Assignments whose value is used, "(a = b) * 2", as comma
 * expressions, "(a = b, a) * 2" (FlattenCommasStmt then makes statements of them).
 */

static expr *lExpandAssignmentValue(expr *fExpr, int IsValue)
{
    expr *idxAssigns = NULL, *lExpr;

    if (!fExpr)
        return fExpr;
    switch (fExpr->common.kind) {
    case UNARY_N:
        fExpr->un.arg = lExpandAssignmentValue(fExpr->un.arg, 1);
        break;
    case BINARY_N:
        if (fExpr->bin.op == COMMA_OP) {
            fExpr->bin.left = lExpandAssignmentValue(fExpr->bin.left, 0);
            fExpr->bin.right = lExpandAssignmentValue(fExpr->bin.right, IsValue);
            break;
        }
        fExpr->bin.left = lExpandAssignmentValue(fExpr->bin.left, 1);
        fExpr->bin.right = lExpandAssignmentValue(fExpr->bin.right, 1);
        if (IsValue && (fExpr->bin.op == ASSIGN_OP || fExpr->bin.op == ASSIGN_V_OP ||
                        fExpr->bin.op == ASSIGN_GEN_OP)) {
            if (IsArrayIndex(fExpr->bin.left))
                idxAssigns = PutIndexEpxrsInTemps(fExpr->bin.left);
            lExpr = (expr *) NewBinopNode(COMMA_OP, fExpr, DupExpr(fExpr->bin.left));
            lExpr->common.type = fExpr->common.type;
            if (idxAssigns) {
                lExpr = (expr *) NewBinopNode(COMMA_OP, idxAssigns, lExpr);
                lExpr->common.type = fExpr->common.type;
            }
            fExpr = lExpr;
        }
        break;
    case TRINARY_N:
        fExpr->tri.arg1 = lExpandAssignmentValue(fExpr->tri.arg1, 1);
        fExpr->tri.arg2 = lExpandAssignmentValue(fExpr->tri.arg2, 1);
        fExpr->tri.arg3 = lExpandAssignmentValue(fExpr->tri.arg3, 1);
        break;
    default:
        break;
    }
    return fExpr;
} // lExpandAssignmentValue

static stmt *ExpandAssignmentValuesStmt(stmt *fStmt, void *arg1, int arg2)
{
    switch (fStmt->commonst.kind) {
    case EXPR_STMT:
        fStmt->exprst.exp = lExpandAssignmentValue(fStmt->exprst.exp, 0);
        break;
    case IF_STMT:
        fStmt->ifst.cond = lExpandAssignmentValue(fStmt->ifst.cond, 1);
        break;
    case DISCARD_STMT:
        fStmt->discardst.cond = lExpandAssignmentValue(fStmt->discardst.cond, 1);
        break;
    default:            // (returns are assignments by now; loop conditions have none: NewLoopStmt)
        break;
    }
    return fStmt;
} // ExpandAssignmentValuesStmt

typedef struct MData_rec {
    Scope *scope;
    int numtemps;
    StmtList statements;
} MData;

/*
 * IsConstant()
 *
 */

int IsConstant(expr *fExpr)
{
    switch (fExpr->common.kind) {
    case CONST_N:
        return 1;
    default:
        break;
    }
    return 0;
} // IsConstant

/*
 * IsVariable()
 *
 */

int IsVariable(expr *fExpr)
{
    switch (fExpr->common.kind) {
    case SYMB_N:
        return 1;
    default:
        break;
    }
    return 0;
} // IsVariable

/*
 * IsCompileTimeAddress()
 *
 */

int IsCompileTimeAddress(expr *fExpr)
{
    if (fExpr->common.IsLValue) {
        switch (fExpr->common.kind) {
        case SYMB_N:
            return 1;
        case BINARY_N:
            switch (fExpr->bin.op) {
            case MEMBER_SELECTOR_OP:
                return IsCompileTimeAddress(fExpr->bin.left);
            case ARRAY_INDEX_OP:
                if (IsCompileTimeAddress(fExpr->bin.left)) {
                    if (IsConstant(fExpr->bin.right)) {
                        return 1;
                    }
                }
                break;
            default:
                break;
            }
            break;
        default:
            break;
        }
    }
    return 0;
} // IsCompileTimeAddress

/*
 * GetConstIndex()
 *
 */

int GetConstIndex(expr *fExpr)
{
    switch (fExpr->common.kind) {
    case CONST_N:
        switch (fExpr->co.op) {
        case ICONST_OP:
        case BCONST_OP:
            return fExpr->co.val[0].i;
            break;
        case FCONST_OP:
        case HCONST_OP:
        case XCONST_OP:
            return (int) fExpr->co.val[0].f;
            break;
        default:
            break;
        }
        break;
    default:
        break;
    }
    return 0;
} // GetConstIndex

///////////////////////////////////////////////////////////////////////////////////////////////
////////////////////// Flatten comma expressions into statement lists /////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

static int IsComma(const expr *fExpr)
{
    return fExpr && fExpr->common.kind == BINARY_N && fExpr->bin.op == COMMA_OP;
} // IsComma

/*
 * FlattenCommasExpr()
 *
 * op (a, b) -> a, (op b)
 * (a, b) op c -> a, (b op c)
 * A[e1]...[eN] = (b, c) -> (tmp1 = e1), ..., (tmpN = eN), b, A[tmp1]...[tmpN] = c
 * a = (b, c) -> b, a = c
 * a op (b, c) -> (tmpa = a), b, (tmpa op c)
 * (a, b) ? c : d -> a, (b ? c : d)
 * a ? (b, c) : d -> (tmpa = a), b, (tmpa ? c : d)
 * a ? b : (c, d) -> (tmpa = a), (tmpb = b), c, (tmpa ? tmpb : d)
 */

static expr *FlattenCommasExpr(expr *fExpr, void *arg1, int arg2)
{
    switch (fExpr->common.kind) {
    case UNARY_N:
        if (IsComma(fExpr->un.arg)) {
            expr *comma = fExpr->un.arg;
            fExpr->un.arg = comma->bin.right;
            fExpr = (expr *) NewBinopNode(COMMA_OP, comma->bin.left, fExpr);
        }
        break;
    case BINARY_N: {
        binary *bin = &fExpr->bin;
        if (IsComma(bin->left)) {
            expr *comma = bin->left;
            bin->left = comma->bin.right;
            fExpr = (expr *) NewBinopNode(COMMA_OP, comma->bin.left, (expr *) bin);
        }
        if (bin->right && IsComma(bin->right)) {
            // Assignments/lvalues are special
            if (bin->op == ASSIGN_OP || bin->op == ASSIGN_V_OP) {
                expr *idxAssigns = IsArrayIndex(bin->left)
                    ? PutIndexEpxrsInTemps(bin->left) : NULL;
                fExpr = (expr *) NewBinopNode(COMMA_OP, bin->right->bin.left,
                                              fExpr);
                bin->right = bin->right->bin.right;
                if (idxAssigns)
                    fExpr = (expr *) NewBinopNode(COMMA_OP, idxAssigns, fExpr);
            } else if (bin->op != COMMA_OP) {
                // no need to lift comma ops above a comma op
                expr *comma = bin->right;
                expr *tmp = (expr *) NewTmp(bin->left);
                expr *assign = NewSimpleAssignment(Cg->pLastSourceLoc, tmp, bin->left, 0);
                bin->left = DupNode(tmp);
                bin->right = comma->bin.right;
                fExpr = (expr *) NewBinopNode(COMMA_OP, comma->bin.left, (expr *) bin);
                fExpr = (expr *) NewBinopNode(COMMA_OP, assign, fExpr);
            }
        }
        break;
    }
    case TRINARY_N: {
        trinary *tri = &fExpr->tri;
        if (IsComma(tri->arg1)) {
            expr *comma = tri->arg1;
            tri->arg1 = comma->bin.right;
            fExpr = (expr *) NewBinopNode(COMMA_OP, comma->bin.left, (expr *) tri);
        }
        if (IsComma(tri->arg2)) {
            expr *comma = tri->arg2;
            expr *tmp = (expr *) NewTmp(tri->arg1);
            expr *assign = NewSimpleAssignment(Cg->pLastSourceLoc, tmp, tri->arg1, 0);
            tri->arg1 = DupNode(tmp);
            tri->arg2 = comma->bin.right;
            fExpr = (expr *) NewBinopNode(COMMA_OP, comma->bin.left, (expr *) tri);
            fExpr = (expr *) NewBinopNode(COMMA_OP, assign, fExpr);
        }
        if (IsComma(tri->arg3)) {
            expr *comma = tri->arg3;
            expr *tmp1 = (expr *) NewTmp(tri->arg1);
            expr *tmp2 = (expr *) NewTmp(tri->arg2);
            expr *assign1 = NewSimpleAssignment(Cg->pLastSourceLoc, tmp1, tri->arg1, 0);
            expr *assign2 = NewSimpleAssignment(Cg->pLastSourceLoc, tmp2, tri->arg2, 0);
            tri->arg1 = DupNode(tmp1);
            tri->arg2 = DupNode(tmp2);
            tri->arg3 = comma->bin.right;
            fExpr = (expr *) NewBinopNode(COMMA_OP, comma->bin.left, (expr *) tri);
            fExpr = (expr *) NewBinopNode(COMMA_OP, assign2, fExpr);
            fExpr = (expr *) NewBinopNode(COMMA_OP, assign1, fExpr);
        }
        break;
    }
    }

    return fExpr;
} // FlattenCommasExpr

/*
 * LinearizeCommasExpr() - Gets rid of all top-level comma expressions
 * by pulling them out into an expression list (returned through
 * arg1).
 *
 */

static expr *LinearizeCommasExpr(expr *fExpr, void *arg1, int arg2)
{
    stmt ** fStmts = (stmt **) arg1;
    while (IsComma(fExpr)) {
        // (the left one may be another: "a = b = c = d")
        expr *lExpr = LinearizeCommasExpr(fExpr->bin.left, arg1, arg2);
        stmt * fStmt = (stmt *) NewExprStmt(Cg->pLastSourceLoc, lExpr);
        *fStmts = ConcatStmts(*fStmts, fStmt);
        fExpr = fExpr->bin.right;
    }

    return fExpr;
} // LinearizeCommasExpr

/*
 * FlattenCommas()
 *
 */

static stmt *FlattenCommasStmt(stmt *fStmt, void *arg1, int arg2)
{
    stmt *preCommaStmts = NULL;
    PreApplyToExpressionsLocal(FlattenCommasExpr, fStmt, NULL, 0);
    PreApplyToExpressionsLocal(LinearizeCommasExpr, fStmt, &preCommaStmts, 0);
    return ConcatStmts(preCommaStmts, fStmt);
} // FlattenCommas

///////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////// Chop Matrices up into Vectors ///////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * DeconstructMatricesExpr()
 *
 */

expr *DeconstructMatricesExpr(expr *fExpr, void *arg1, int arg2)
{
    Symbol *lSymb;
    MData *mdata;
    Type *lType;
    int base, len, len2;
    int vname, index;

    mdata = (MData *) arg1;
    switch (fExpr->common.kind) {
    case BINARY_N:
        switch (fExpr->bin.op) {
        case ARRAY_INDEX_OP:
            lType = fExpr->bin.type;
            if (IsMatrix(fExpr->bin.left->common.type, &len, &len2)) {
                base = GetBase(lType);
                if (IsConstant(fExpr->bin.right)) {
                    if (IsVariable(fExpr->bin.left)) {
                        index = GetConstIndex(fExpr->bin.right);
                        vname = GenerateIndexName(fExpr->bin.left, index);
                        lSymb = LookUpLocalSymbol(mdata->scope, vname);
                        if (!lSymb)
                            lSymb = DefineVar(&lSymb->loc, mdata->scope, vname, lType);
                        fExpr = GenSymb(lSymb);
                    } else {
                        SemanticError(Cg->pLastSourceLoc, ERROR___MATRIX_NOT_SIMPLE);
                    }
                } else {
                    SemanticError(Cg->pLastSourceLoc, ERROR___ARRAY_INDEX_NOT_CONSTANT);
                }
            }
            break;
        default:
            break;
        }
        break;
    default:
        break;
    }
    return fExpr;
} // DeconstructMatricesExpr

/*
 * DeconstructMatricesStmt()
 *
 */

stmt *DeconstructMatricesStmt(stmt *fStmt, void *arg1, int arg2)
{
    MData *mdata;

    mdata = (MData *) arg1;
    mdata->statements.first = mdata->statements.last = NULL;
    PostApplyToExpressionsLocal(DeconstructMatricesExpr, fStmt, arg1, arg2);
    if (mdata->statements.first) {
        mdata->statements.last->commonst.next = fStmt;
        fStmt = mdata->statements.first;
    }
    return fStmt;
} // DeconstructMatricesStmt

/*
 * DeconstructMatrices()
 *
 */

stmt *DeconstructMatrices(Scope *fscope, stmt *fStmt)
{
    MData mdata;

    InternalError(Cg->pLastSourceLoc, ERROR___NO_MATRIX_DECONSTRUCTION);
    mdata.scope = fscope;
    mdata.numtemps = 0;
    fStmt = PreApplyToStatements(DeconstructMatricesStmt, fStmt, &mdata, 0);
    return fStmt;
} // DeconstructMatrices

///////////////////////////////////////////////////////////////////////////////////////////////
/////////////////////////////////// Flatten Struct Assignments ////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * AssignStructMembers() - Assign individual memebers of one struct to another.
 *
 */

/* Is e "(S) c", a struct every member of which is c (see NewCastOperator)? */
static int IsStructFill(expr *e)
{
    return e && e->common.kind == UNARY_N && e->un.op == CAST_CS_OP && IsStruct(e->common.type);
}

static void AssignStructMembers(StmtList *fStatements, int fop, Type *fType, expr *varExpr,
                                expr *valExpr, expr *condExpr, int VectorCond);

/*
 * AssignValue() - Assign valExpr to varExpr, both of type fType: one assignment for a scalar,
 *         vector or matrix, one per member of a struct, one per element of an array.
 *
 */

static void AssignValue(StmtList *fStatements, int fop, Type *fType, expr *varExpr,
                        expr *valExpr, expr *condExpr, int VectorCond)
{
    expr *lExpr, *rExpr;
    int base, len = 0, len2 = 0, ii;
    stmt *lStmt;

    if (IsScalar(fType) || IsVector(fType, &len) || IsMatrix(fType, &len, &len2)) {
        base = GetBase(fType);
        lExpr = varExpr;
        rExpr = valExpr;
        if (condExpr != NULL) {
            if (len2 > 0) {
                lExpr = GenCondGenAssign(lExpr, rExpr, condExpr);
            } else if (len > 0) {
                if (VectorCond) {
                    lExpr = GenCondSVAssign(lExpr, rExpr, condExpr, base, len);
                } else {
                    lExpr = GenCondVAssign(lExpr, rExpr, condExpr, base, len);
                }
            } else {
                lExpr = GenCondSAssign(lExpr, rExpr, condExpr, base);
            }
        } else {
            if (len2 > 0) {
                lExpr = GenMAssign(lExpr, rExpr, base, len, len2);
            } else if (len > 0) {
                lExpr = GenVAssign(lExpr, rExpr, base, len);
            } else {
                lExpr = GenSAssign(lExpr, rExpr, base);
            }
        }
        lStmt = (stmt *) NewExprStmt(Cg->pLastSourceLoc, lExpr);
        AppendStatements(fStatements, lStmt);
        return;
    }
    switch (GetCategory(fType)) {
    case TYPE_CATEGORY_STRUCT:
        AssignStructMembers(fStatements, fop, fType, varExpr, valExpr, condExpr, VectorCond);
        break;
    case TYPE_CATEGORY_ARRAY:
        // an array that is not a vector or matrix: element by element
        for (ii = 0; ii < fType->arr.numels; ii++) {
            lExpr = (expr *) NewBinopNode(ARRAY_INDEX_OP, DupExpr(varExpr), GenIntConst(ii));
            lExpr->common.type = fType->arr.eltype;
            lExpr->common.IsLValue = 1;
            if (IsStructFill(valExpr)) {
                rExpr = NewCastOperator(Cg->pLastSourceLoc, DupExpr(valExpr->un.arg), fType->arr.eltype);
            } else {
                rExpr = (expr *) NewBinopNode(ARRAY_INDEX_OP, DupExpr(valExpr), GenIntConst(ii));
                rExpr->common.type = fType->arr.eltype;
            }
            AssignValue(fStatements, fop, fType->arr.eltype, lExpr, rExpr, condExpr, VectorCond);
        }
        break;
    default:
        break;
    }
} // AssignValue

static void AssignStructMembers(StmtList *fStatements, int fop, Type *fType, expr *varExpr,
                                expr *valExpr, expr *condExpr, int VectorCond)
{
    expr *lExpr, *mExpr, *rExpr;
    Symbol *lSymb;
    Type *lType;

    for (lSymb = fType->str.members->symbols; lSymb; lSymb = lSymb->next) {
        lType = lSymb->type;
        lExpr = DupExpr(varExpr);
        mExpr = GenMember(lSymb);
        lExpr = GenMemberSelector(lExpr, mExpr);
        if (IsStructFill(valExpr)) {
            // "(S) c": the member is c converted to its type; for an array, every element
            if (IsScalar(lType) || IsVector(lType, NULL) || IsMatrix(lType, NULL, NULL) || IsStruct(lType))
                rExpr = NewCastOperator(Cg->pLastSourceLoc, DupExpr(valExpr->un.arg), lType);
            else
                rExpr = valExpr;
        } else {
            rExpr = DupExpr(valExpr);
            mExpr = GenMember(lSymb);
            rExpr = GenMemberSelector(rExpr, mExpr);
        }
        AssignValue(fStatements, fop, lType, lExpr, rExpr, condExpr, VectorCond);
    }
} // AssignStructMembers

/*
 * FlattenStructAssignment() - Convert struct assignments into multiple assignments of members.
 *
 */

stmt *FlattenStructAssignment(stmt *fStmt, void *arg1, int flevel)
{
    stmt *rStmt;
    expr *eExpr, *lExpr, *rExpr, *cExpr;
    int lop, lsubop;
    StmtList lStatements;
    Type *lType;

    if (fStmt) {
        switch (fStmt->commonst.kind) {
        case EXPR_STMT:
            eExpr = fStmt->exprst.exp;
            if (IsAssignSVOp(eExpr)) {
                lType = eExpr->bin.type;
                if (IsCategory(lType, TYPE_CATEGORY_ARRAY) && !IsVector(lType, NULL) && !IsMatrix(lType, NULL, NULL)) {
                    // an array (of scalars, vectors, matrices, structs or arrays): element by element
                    lStatements.first = NULL;
                    lStatements.last = NULL;
                    if (IsAssignCondSVOp(eExpr)) {
                        cExpr = eExpr->tri.arg2;
                        AssignValue(&lStatements, eExpr->tri.op, lType, eExpr->tri.arg1, eExpr->tri.arg3,
                                    cExpr, !IsScalar(cExpr->common.type));
                    } else {
                        AssignValue(&lStatements, eExpr->bin.op, lType, eExpr->bin.left, eExpr->bin.right,
                                    NULL, 0);
                    }
                    rStmt = lStatements.first;
                } else if (IsStruct(lType)) {
                    if (IsAssignCondSVOp(eExpr)) {
                        lop = eExpr->tri.op;
                        lExpr = eExpr->tri.arg1;
                        cExpr = eExpr->tri.arg2;
                        rExpr = eExpr->tri.arg3;
                        if (IsScalar(cExpr->common.type)) {
                            AssignStructMembers(&lStatements, lop, lType, lExpr, rExpr, cExpr, 0);
                        } else {
                            AssignStructMembers(&lStatements, lop, lType, lExpr, rExpr, cExpr, 1);
                        }
                        rStmt = lStatements.first;
                    } else {
                        lop = eExpr->bin.op;
                        lExpr = eExpr->bin.left;
                        rExpr = eExpr->bin.right;
                        lsubop = eExpr->bin.subop;
                        lStatements.first = NULL;
                        lStatements.last = NULL;
                        AssignStructMembers(&lStatements, lop, lType, lExpr, rExpr, NULL, 0);
                        rStmt = lStatements.first;
                    }
                } else {
                    rStmt = fStmt;
                }
            } else {
                rStmt = fStmt;
            }
            break;
        default:
            rStmt = fStmt;
            break;
        }
    } else {
        rStmt = fStmt;
    }
    return rStmt;
} // FlattenStructAssignment

/*
 * FlattenStructAssignments() - Convert struct assignments into multiple member assignments.
 *  
 */

static stmt *FlattenStructAssignments(Scope *fScope, stmt *fStmt)
{
    stmt *lStmt;

    lStmt = PreApplyToStatements(FlattenStructAssignment, fStmt, NULL, 0);
    return lStmt;
} // FlattenStructAssignments


///////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////// Flatten If Statements ///////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * FlattenIfStatementsStmt() - Convert if statements into conditional assignments.
 *
 *     if (A > B)
 *         C = D;
 *     else
 *         E = F;
 *
 * becomes:
 *
 *     $if1 = A > B;
 *     C@@($if1) = D;
 *     E@@(!$if1) = F;
 *
 * and:
 *
 *     if (A > B)
 *         if (C > D)
 *             E = F;
 *         else
 *             G = H;
 *     else
 *         if (J > K)
 *             L = M;
 *         else
 *             N = P;
 *
 * becomes:
 *
 *     $if1 = A > B;
 *     $ife2 = C > D;
 *     $if2 = $if1 && $ife2;
 *     E@@($if2) = F;
 *     $if2 = $if1 && !$ife2;
 *     G@@($if2) = H;
 *     $ife2 = J > K;
 *     $if2 = !$if1 && $ife2;
 *     L@@($if2) = M;
 *     $if2 = !$if1 && !$ife2;
 *     N@@($if2) = P;
 *
 * An if one level deeper combines its own condition with the enclosing if's combined one:
 * "$if3 = $if2 && $ife3".
 *
 * Existing conditional assignments:
 *
 *     A@@XZ = B;
 *     C@@(D) = E;
 *
 * become:
 *
 *     A@@({ $if1, 0, $if1, 0 }) = B;
 *     C@@($if1@xyzw && D) = E;     or:        C@@($if1 && D) = E;
 *
 * Issues:
 *
 *   1) "out" parameters to function calls: not a problem if function calls
 *      have been previously inlined.
 *   2) Assumes "chained" assignments have already been split into simple assignments.
 *   3) Assumes all large asignments (structs, matrices, vectors > 4) have been eliminated.
 *
 */

typedef struct FlattenIf_Rec {
    Scope *funScope;
    Symbol *ifSymbTotal;  // Current combined if value: "$if2" for level 2, NULL for level 0.
    Symbol *ifSymbParent; // Enclosing if's combined value: "$if1" for level 2, NULL for level <= 1.
    Symbol *ifSymbLocal;  // Current level's simple if value:  "$ife2" for level 2
    int top, ntop;        // Number of the current top-level if, and of the last one
} FlattenIf;

/*
 * lIfAtom() - "$if2_7": the variable of level 2 within the 7th top-level if.  Each top-level if
 *         has its own variables, so that one inside an if that stays a branch is not also
 *         written outside it.
 */

static int lIfAtom(const char *root, int level, int top)
{
    char buf[64];

    sprintf(buf, "%s%d_%d", root, level, top);
    return AddAtom(atable, buf);
} // lIfAtom

/*
 * NeedsBranch() - Does this statement list hold a loop, break or continue?  An if statement
 *         around one cannot become conditional assignments; it stays for the code generator
 *         to turn into a branch.
 */

static int NeedsBranch(stmt *fStmt)
{
    for (; fStmt; fStmt = fStmt->commonst.next) {
        switch (fStmt->commonst.kind) {
        case WHILE_STMT:
        case DO_STMT:
        case FOR_STMT:
        case BREAK_STMT:
        case CONTINUE_STMT:
            return 1;
        case IF_STMT:
            if (NeedsBranch(fStmt->ifst.thenstmt) || NeedsBranch(fStmt->ifst.elsestmt))
                return 1;
            break;
        case BLOCK_STMT:
            if (NeedsBranch(fStmt->blockst.body))
                return 1;
            break;
        default:
            break;
        }
    }
    return 0;
} // NeedsBranch

/*
 * HasIf() - Does this statement list hold an if statement?  With CAPS_BRANCH_NESTED_IFS an if
 *         around one stays a branch: flattened, every inner condition would have to be combined
 *         with the outer one.
 */

static int lBranchNestedIfs;

/* The if statements inside loops: there an if around another is flattened as before (the
   reference compiler keeps a spot light's nested test in a light loop as conditional writes). */
static stmt **lLoopIfs;
static int lnLoopIfs, lmaxLoopIfs;

static void FindLoopIfs(stmt *fStmt, int inLoop)
{
    for (; fStmt; fStmt = fStmt->commonst.next) {
        switch (fStmt->commonst.kind) {
        case IF_STMT:
            if (inLoop) {
                if (lnLoopIfs == lmaxLoopIfs) {
                    int max = lmaxLoopIfs ? lmaxLoopIfs * 2 : 16;

                    lLoopIfs = (stmt **) mem_Check((realloc)(lLoopIfs, max * sizeof(stmt *)));
                    lmaxLoopIfs = max;          // (the list stays for the next compilation)
                }
                lLoopIfs[lnLoopIfs++] = fStmt;
            }
            FindLoopIfs(fStmt->ifst.thenstmt, inLoop);
            FindLoopIfs(fStmt->ifst.elsestmt, inLoop);
            break;
        case WHILE_STMT:
        case DO_STMT:
            FindLoopIfs(fStmt->whilest.body, 1);
            break;
        case FOR_STMT:
            FindLoopIfs(fStmt->forst.body, 1);
            break;
        case BLOCK_STMT:
            FindLoopIfs(fStmt->blockst.body, inLoop);
            break;
        default:
            break;
        }
    }
} // FindLoopIfs

static int IsLoopIf(stmt *fStmt)
{
    int ii;

    for (ii = 0; ii < lnLoopIfs; ii++)
        if (lLoopIfs[ii] == fStmt)
            return 1;
    return 0;
} // IsLoopIf

static int HasIf(stmt *fStmt)
{
    for (; fStmt; fStmt = fStmt->commonst.next) {
        if (fStmt->commonst.kind == IF_STMT)
            return 1;
        if (fStmt->commonst.kind == BLOCK_STMT && HasIf(fStmt->blockst.body))
            return 1;
    }
    return 0;
} // HasIf

/*
 * HasSelect() - Does this statement list hold a select ("c ? a : b")?  With CAPS_BRANCH_SELECTS an
 *         if around one stays a branch: flattened, each select would be computed into a temporary
 *         and copied under the if's condition ("otc = genMode == 1 ? mul(v, P) : otc" in a
 *         texture coordinate generation block), where in a branch it is a single conditional
 *         write, as the reference compiler has it.
 */

static int lBranchSelects;

static int HasSelectExpr(expr *e)
{
    if (!e)
        return 0;
    switch (e->common.kind) {
    case UNARY_N:
        return HasSelectExpr(e->un.arg);
    case BINARY_N:
        return HasSelectExpr(e->bin.left) || HasSelectExpr(e->bin.right);
    case TRINARY_N:
        if (e->tri.op == COND_OP || e->tri.op == COND_V_OP || e->tri.op == COND_SV_OP || e->tri.op == COND_GEN_OP)
            return 1;
        return HasSelectExpr(e->tri.arg1) || HasSelectExpr(e->tri.arg2) || HasSelectExpr(e->tri.arg3);
    default:
        return 0;
    }
}

static int HasSelect(stmt *fStmt)
{
    for (; fStmt; fStmt = fStmt->commonst.next) {
        if (fStmt->commonst.kind == EXPR_STMT && HasSelectExpr(fStmt->exprst.exp))
            return 1;
        if (fStmt->commonst.kind == BLOCK_STMT && HasSelect(fStmt->blockst.body))
            return 1;
        if (fStmt->commonst.kind == IF_STMT && (HasSelect(fStmt->ifst.thenstmt) || HasSelect(fStmt->ifst.elsestmt)))
            return 1;
    }
    return 0;
}

/*
 * Ifs on uniforms.  With CAPS_BRANCH_UNIFORM_IFS a large if whose condition is made of uniforms and
 *         constants only stays a branch: all pixels go the same way, and skip the rest.  A branch
 *         takes about five clocks on the RSX, what small ifs hold is computed in less.  Two ifs on
 *         the same condition are flattened: they often repeat a calculation, shared only then.  So
 *         is a chain of several ("if ... else if ... else if ..."): the last one would pay for all
 *         the tests, and what its cases have in common is computed in each.
 */

#define MIN_BRANCH_WORK 40
#define MAX_BRANCH_CHAIN 2

static int lBranchUniformIfs;
typedef struct UniformIf_Rec {
    stmt *ifstmt;
    int flatten;                // there is another one on the same condition, or it is in a chain
    int pixel;                  // no uniform if: an if/else that BranchPixelElse keeps
} UniformIf;

static UniformIf *lUniformIfs;
static int lnUniformIfs, lmaxUniformIfs;

/* The uniforms the program writes: these are variables like any other. */
static Symbol **lWrittenUniforms;
static int lnWrittenUniforms, lmaxWrittenUniforms;

static int IsWrittenUniform(Symbol *fSymb)
{
    int ii;

    for (ii = 0; ii < lnWrittenUniforms; ii++)
        if (lWrittenUniforms[ii] == fSymb)
            return 1;
    return 0;
} // IsWrittenUniform

static expr *FindWrittenUniforms(expr *fExpr, void *arg1, int arg2)
{
    expr *e = NULL;

    if (fExpr->common.kind == UNARY_N &&
        (fExpr->un.op == PREINC_OP || fExpr->un.op == PREDEC_OP ||
         fExpr->un.op == POSTINC_OP || fExpr->un.op == POSTDEC_OP)) {
        e = fExpr->un.arg;
    } else if (fExpr->common.kind == BINARY_N) {
        switch (fExpr->bin.op) {
        case ASSIGN_OP: case ASSIGN_V_OP: case ASSIGN_GEN_OP: case ASSIGN_MASKED_KV_OP: case ASSIGNMINUS_OP:
        case ASSIGNMOD_OP: case ASSIGNPLUS_OP: case ASSIGNSLASH_OP: case ASSIGNSTAR_OP:
            e = fExpr->bin.left;
            break;
        default:
            break;
        }
    } else if (fExpr->common.kind == TRINARY_N &&
               (fExpr->tri.op == ASSIGN_COND_OP || fExpr->tri.op == ASSIGN_COND_V_OP ||
                fExpr->tri.op == ASSIGN_COND_SV_OP || fExpr->tri.op == ASSIGN_COND_GEN_OP)) {
        e = fExpr->tri.arg1;
    }
    while (e && e->common.kind != SYMB_N)
        e = e->common.kind == UNARY_N ? e->un.arg : e->common.kind == BINARY_N ? e->bin.left : NULL;
    if (e && GetDomain(e->sym.symbol->type) == TYPE_DOMAIN_UNIFORM && !IsWrittenUniform(e->sym.symbol)) {
        if (lnWrittenUniforms == lmaxWrittenUniforms) {
            int max = lmaxWrittenUniforms ? lmaxWrittenUniforms * 2 : 16;

            lWrittenUniforms = (Symbol **) mem_Check((realloc)(lWrittenUniforms, max * sizeof(Symbol *)));
            lmaxWrittenUniforms = max;  // (the list stays for the next compilation)
        }
        lWrittenUniforms[lnWrittenUniforms++] = e->sym.symbol;
    }
    return fExpr;
} // FindWrittenUniforms

/*
 * IsUniformCond() - Is this expression made of constants and uniforms (never written) only?
 */

static int IsUniformCond(expr *e, int *nuniforms)
{
    switch (e->common.kind) {
    case SYMB_N:
        if (e->sym.op != VARIABLE_OP)
            return 1;
        (*nuniforms)++;
        return GetDomain(e->sym.symbol->type) == TYPE_DOMAIN_UNIFORM && !IsWrittenUniform(e->sym.symbol);
    case CONST_N:
        return 1;
    case UNARY_N:
        return IsUniformCond(e->un.arg, nuniforms);
    case BINARY_N:
        if (e->bin.op == FUN_CALL_OP || e->bin.op == FUN_BUILTIN_OP || IsAssignSVOp(e) || !e->bin.right)
            return 0;
        return IsUniformCond(e->bin.left, nuniforms) && IsUniformCond(e->bin.right, nuniforms);
    default:
        return 0;
    }
} // IsUniformCond

static int IsSameCond(expr *a, expr *b)
{
    int ii;

    if (!a || !b) // the end of an argument list
        return a == b;
    if (a->common.kind != b->common.kind)
        return 0;
    switch (a->common.kind) {
    case SYMB_N:
        return a->sym.op == b->sym.op && a->sym.symbol == b->sym.symbol;
    case CONST_N:
        if (a->co.op != b->co.op || a->co.subop != b->co.subop)
            return 0;
        for (ii = 0; ii < SUBOP_GET_S(a->co.subop) || ii < 1; ii++)
            if (a->co.val[ii].i != b->co.val[ii].i)
                return 0;
        return 1;
    case UNARY_N:
        return a->un.op == b->un.op && a->un.subop == b->un.subop && IsSameCond(a->un.arg, b->un.arg);
    case BINARY_N:
        return a->bin.op == b->bin.op && a->bin.subop == b->bin.subop &&
               IsSameCond(a->bin.left, b->bin.left) && IsSameCond(a->bin.right, b->bin.right);
    default:
        return 0;
    }
} // IsSameCond

/*
 * ResolveKnownIfs() - An if inside another on the same uniforms is decided there: its statements
 *         that apply take its place.  (Functions called in both branches of an if test an option
 *         again.)
 */

typedef struct KnownCond_Rec {
    struct KnownCond_Rec *outer;
    expr *cond;
    int value;
} KnownCond;

static void ResolveKnownIfs(stmt *fStmt, KnownCond *fKnown)
{
    KnownCond lKnown, *k;
    stmt *lBody;
    int n;

    for (; fStmt; fStmt = fStmt->commonst.next) {
        switch (fStmt->commonst.kind) {
        case IF_STMT:
            n = 0;
            if (!IsUniformCond(fStmt->ifst.cond, &n) || !n) {
                ResolveKnownIfs(fStmt->ifst.thenstmt, fKnown);
                ResolveKnownIfs(fStmt->ifst.elsestmt, fKnown);
                break;
            }
            for (k = fKnown; k && !IsSameCond(k->cond, fStmt->ifst.cond); k = k->outer)
                ;
            if (k) {
                lBody = k->value ? fStmt->ifst.thenstmt : fStmt->ifst.elsestmt;
                fStmt->commonst.kind = BLOCK_STMT;
                fStmt->blockst.body = lBody;
                ResolveKnownIfs(lBody, fKnown);
                break;
            }
            lKnown.outer = fKnown;
            lKnown.cond = fStmt->ifst.cond;
            lKnown.value = 1;
            ResolveKnownIfs(fStmt->ifst.thenstmt, &lKnown);
            lKnown.value = 0;
            ResolveKnownIfs(fStmt->ifst.elsestmt, &lKnown);
            break;
        case WHILE_STMT:
        case DO_STMT:
            ResolveKnownIfs(fStmt->whilest.body, fKnown);
            break;
        case FOR_STMT:
            ResolveKnownIfs(fStmt->forst.body, fKnown);
            break;
        case BLOCK_STMT:
            ResolveKnownIfs(fStmt->blockst.body, fKnown);
            break;
        default:
            break;
        }
    }
} // ResolveKnownIfs

/*
 * ExprWork(), StmtWork() - About how many operations do these take?  Counts up to max.
 */

static int ExprWork(expr *e, int work, int max)
{
    if (!e || work >= max)
        return work;
    switch (e->common.kind) {
    case UNARY_N:
        return ExprWork(e->un.arg, work, max);
    case BINARY_N:
        if (e->bin.op != MEMBER_SELECTOR_OP && e->bin.op != ARRAY_INDEX_OP && e->bin.op != EXPR_LIST_OP &&
            e->bin.op != FUN_ARG_OP && !IsAssignSVOp(e))
            work++;
        return ExprWork(e->bin.right, ExprWork(e->bin.left, work, max), max);
    case TRINARY_N:
        work = ExprWork(e->tri.arg1, work + 1, max);
        return ExprWork(e->tri.arg3, ExprWork(e->tri.arg2, work, max), max);
    default:
        return work;
    }
} // ExprWork

static int StmtWork(stmt *fStmt, int work, int max)
{
    for (; fStmt && work < max; fStmt = fStmt->commonst.next) {
        switch (fStmt->commonst.kind) {
        case EXPR_STMT:
            work = ExprWork(fStmt->exprst.exp, work, max);
            break;
        case IF_STMT:
            work = ExprWork(fStmt->ifst.cond, work, max);
            work = StmtWork(fStmt->ifst.elsestmt, StmtWork(fStmt->ifst.thenstmt, work, max), max);
            break;
        case BLOCK_STMT:
            work = StmtWork(fStmt->blockst.body, work, max);
            break;
        default:
            break;
        }
    }
    return work;
} // StmtWork

/*
 * BranchPixelElse() - Fragment programs: nested if/elses on values computed for each pixel, which pick
 *         one of several calculations, stay branches where a pixel's way through them is much shorter than
 *         all of them together. (BranchPixelIf has the ifs without an else.)
 *
 *             if (c4 != c8) { if (c7 == c5) { ... } else { ... } } else { ... }
 *
 *         Only where the conditions compare such values for equality: most neighbours then go the same
 *         way.  Measured on a PS3 at -O3 (clocks with a noise, with a drawn picture): super_eagle 96, 97 -> 37, 56,
 *         super_2xsai 132, 135 -> 85, 117; 2xbr_v3_7c, on the place in a texel, 137 -> 166: nothing is
 *         skipped there; and 3xbr_v2_1, which saves fewer operations, 231 -> 248, 285.
 */

#define PIXEL_BRANCH_PRICE 10           // what a branch costs, in operations
#define MIN_PIXEL_ELSE_SAVING 30        // what it has to save, by the same count
#define MIN_INNER_ELSE_SAVING 15        // inside of one that stays a branch
#define MAX_COUNTED_WORK 10000

static expr *FindDerivatives(expr *fExpr, void *arg1, int arg2);

static int PixelElseSaving(stmt *fIf);

/* Nothing but comparisons for equality, neither side a constant? */

static int IsPixelEquality(expr *e)
{
    if (e->common.kind == UNARY_N)
        return e->un.op == BNOT_OP && IsPixelEquality(e->un.arg);
    if (e->common.kind != BINARY_N)
        return 0;
    if (e->bin.op == BAND_OP || e->bin.op == BOR_OP)
        return IsPixelEquality(e->bin.left) && IsPixelEquality(e->bin.right);
    return (e->bin.op == EQ_OP || e->bin.op == NE_OP) && e->bin.left->common.kind != CONST_N &&
           e->bin.right->common.kind != CONST_N;
} // IsPixelEquality

/* What the ones in these statements save, if they stay branches. */

static int InnerElseSaving(stmt *fStmt)
{
    int lSaving = 0, n;

    for (; fStmt; fStmt = fStmt->commonst.next) {
        if (fStmt->commonst.kind == BLOCK_STMT)
            lSaving += InnerElseSaving(fStmt->blockst.body);
        else if (fStmt->commonst.kind == IF_STMT && (n = PixelElseSaving(fStmt)) >= MIN_INNER_ELSE_SAVING)
            lSaving += n;
    }
    return lSaving;
} // InnerElseSaving

/* The operations that a branch saves, about: of all of them the ones of a pixel's way, between the
   average of the two sides and the longer one; less than 0 where it can't be one. */

static int PixelElseSaving(stmt *fIf)
{
    int lSide[2], lAll, lSaving, ii, n = 0;
    stmt *lStmt;

    if (!fIf->ifst.elsestmt || !IsPixelEquality(fIf->ifst.cond) || IsUniformCond(fIf->ifst.cond, &n) ||
        NeedsBranch(fIf->ifst.thenstmt) || NeedsBranch(fIf->ifst.elsestmt))
        return -1;
    n = 0;
    PostApplyToExpressions(FindDerivatives, fIf->ifst.thenstmt, &n, 0);
    PostApplyToExpressions(FindDerivatives, fIf->ifst.elsestmt, &n, 0);
    if (n)
        return -1;
    for (ii = lAll = 0; ii < 2; ii++) {
        lStmt = ii ? fIf->ifst.elsestmt : fIf->ifst.thenstmt;
        lSide[ii] = StmtWork(lStmt, 0, MAX_COUNTED_WORK);
        lAll += lSide[ii];
        lSide[ii] -= InnerElseSaving(lStmt);
    }
    lSaving = lSide[0] > lSide[1] ? lSide[0] - lSide[1] : lSide[1] - lSide[0];
    return lAll - PIXEL_BRANCH_PRICE - (lSide[0] + lSide[1]) / 2 - lSaving / 4;
} // PixelElseSaving

/* Outside of loops: there ifs are flattened as before. */

static void AddUniformIf(stmt *fIf, int fPixel)
{
    if (lnUniformIfs == lmaxUniformIfs) {
        int max = lmaxUniformIfs ? lmaxUniformIfs * 2 : 16;

        lUniformIfs = (UniformIf *) mem_Check((realloc)(lUniformIfs, max * sizeof(UniformIf)));
        lmaxUniformIfs = max;       // (the list stays for the next compilation)
    }
    lUniformIfs[lnUniformIfs].ifstmt = fIf;
    lUniformIfs[lnUniformIfs].pixel = fPixel;
    lUniformIfs[lnUniformIfs++].flatten = 0;
} // AddUniformIf

static void FindUniformIfs(stmt *fStmt)
{
    int n;

    for (; fStmt; fStmt = fStmt->commonst.next) {
        switch (fStmt->commonst.kind) {
        case IF_STMT:
            n = 0;
            if (IsUniformCond(fStmt->ifst.cond, &n) && n &&
                StmtWork(fStmt->ifst.elsestmt, StmtWork(fStmt->ifst.thenstmt, 0, MIN_BRANCH_WORK), MIN_BRANCH_WORK) >=
                    MIN_BRANCH_WORK)
                AddUniformIf(fStmt, 0);
            FindUniformIfs(fStmt->ifst.thenstmt);
            FindUniformIfs(fStmt->ifst.elsestmt);
            break;
        case BLOCK_STMT:
            FindUniformIfs(fStmt->blockst.body);
            break;
        default:
            break;
        }
    }
} // FindUniformIfs

/* Finds those to keep, inner: in one of them.  Returns whether there are any. */

static int BranchPixelElse(stmt *fStmt, int inner)
{
    int lAny = 0, lKeep;

    for (; fStmt; fStmt = fStmt->commonst.next) {
        if (fStmt->commonst.kind == BLOCK_STMT) {
            lAny |= BranchPixelElse(fStmt->blockst.body, inner);
        } else if (fStmt->commonst.kind == IF_STMT) {
            lKeep = PixelElseSaving(fStmt) >= (inner ? MIN_INNER_ELSE_SAVING : MIN_PIXEL_ELSE_SAVING);
            if (lKeep) {
                AddUniformIf(fStmt, 1);
                BranchPixelElse(fStmt->ifst.thenstmt, 1);
                BranchPixelElse(fStmt->ifst.elsestmt, 1);
                lAny = 1;
            }
        }
    }
    return lAny;
} // BranchPixelElse

/* The one that is all the else part of this one holds, or NULL. */

static UniformIf *NextInChain(UniformIf *fIf)
{
    stmt *lStmt = fIf->ifstmt->ifst.elsestmt;
    int ii;

    while (lStmt && lStmt->commonst.kind == BLOCK_STMT && !lStmt->commonst.next)
        lStmt = lStmt->blockst.body;
    if (lStmt && !lStmt->commonst.next)
        for (ii = 0; ii < lnUniformIfs; ii++)
            if (lUniformIfs[ii].ifstmt == lStmt)
                return &lUniformIfs[ii];
    return NULL;
} // NextInChain

static void FindFlattenedUniformIfs(void)
{
    UniformIf *lIf;
    int ii, jj, n;

    for (ii = 0; ii < lnUniformIfs; ii++) {
        for (jj = 0; jj < ii; jj++)
            if (!lUniformIfs[ii].pixel && !lUniformIfs[jj].pixel &&
                !(lUniformIfs[ii].flatten && lUniformIfs[jj].flatten) &&
                IsSameCond(lUniformIfs[ii].ifstmt->ifst.cond, lUniformIfs[jj].ifstmt->ifst.cond))
                lUniformIfs[ii].flatten = lUniformIfs[jj].flatten = 1;
    }
    for (ii = 0; ii < lnUniformIfs; ii++) {
        if (lUniformIfs[ii].pixel)
            continue;
        for (n = 0, lIf = &lUniformIfs[ii]; lIf && n <= MAX_BRANCH_CHAIN; lIf = NextInChain(lIf))
            n++;
        if (n > MAX_BRANCH_CHAIN)
            for (lIf = &lUniformIfs[ii]; lIf; lIf = NextInChain(lIf))
                lIf->flatten = 1;
    }
} // FindFlattenedUniformIfs

/*
 * BranchPixelIf() - Fragment programs: a large if on a value computed for each pixel stays a branch as
 *         well.  The RSX skips its statements where no pixel of an area needs them; where one does, a
 *         flattened if costs about the same.  Only the last if outside of others: each one more keeps
 *         what the later ones read in registers, and every register makes the whole program slower.
 *         For the same reason what follows the if goes into both of its branches, the results of its
 *         statements needn't be held for it then:
 *
 *             d0 = t; d1 = t; if (c) { d0 = f; d1 = g; } o = lerp(d0, d1, x);
 *
 *         becomes
 *
 *             if (!c) { o = lerp(t, t, x); } else { d0 = t; d1 = t; d0 = f; d1 = g; o = lerp(d0, d1, x); }
 *
 *         The short branch is the first one: registers it reads would otherwise be taken for all of
 *         the long one.  Not where there are texture lookups or derivatives in the branches: these take
 *         the differences to the neighbours, which may be in the other one.
 *
 *         Large ifs that follow each other, none changing what a later one tests, are skipped together:
 *
 *             if (c0) { ... } if (c1) { ... }  ->  if (c0 || c1) { if (c0) { ... } if (c1) { ... } }
 *
 *         and the last of them can be a branch in this one as well (PixelIfGroup).
 *
 *         A program that takes too many registers this way is compiled without (CompileProgram).
 *
 *         Measured on a PS3: below MIN_PIXEL_BRANCH_WORK programs became up to 16% slower where
 *         nothing is skipped.
 */

#define MIN_PIXEL_BRANCH_WORK 200
#define MAX_PIXEL_BRANCH_TAIL 200

int PixelIfBranches;            // is there one? -1: the program didn't fit with it, and is generated again
static stmt *lPixelIf;          // it
static stmt *lInnerPixelIf;     // one in the long side of it, or NULL
static stmt *lFlatStatements;   // the program without it
static int lTailMark;           // (its address marks the tail's own variables, in tempptr)

/* x or x[1]: the variable, or NULL. */

static Symbol *PlaceSymbol(expr *e)
{
    while (e && e->common.kind == BINARY_N && e->bin.op == ARRAY_INDEX_OP && e->bin.right->common.kind == CONST_N)
        e = e->bin.left;
    return e && e->common.kind == SYMB_N && e->sym.op == VARIABLE_OP ? e->sym.symbol : NULL;
} // PlaceSymbol

/* The variable an expression assigns to, whole or in part, or NULL. */

static Symbol *AssignedSymbol(expr *e)
{
    if (e->common.kind == BINARY_N && IsAssignSVOp(e))
        e = e->bin.left;
    else if (e->common.kind == TRINARY_N &&
             (e->tri.op == ASSIGN_COND_OP || e->tri.op == ASSIGN_COND_V_OP || e->tri.op == ASSIGN_COND_SV_OP ||
              e->tri.op == ASSIGN_COND_GEN_OP))
        e = e->tri.arg1;
    else
        return NULL;
    while (e && e->common.kind != SYMB_N)
        e = e->common.kind == UNARY_N ? e->un.arg : e->common.kind == BINARY_N ? e->bin.left : NULL;
    return e && e->sym.op == VARIABLE_OP ? e->sym.symbol : NULL;
} // AssignedSymbol

/* "x = y;" with variables or elements of arrays: is it that? */

static int IsPlaceCopy(stmt *fStmt)
{
    expr *e = fStmt->commonst.kind == EXPR_STMT ? fStmt->exprst.exp : NULL;

    return e && e->common.kind == BINARY_N &&
           (e->bin.op == ASSIGN_OP || e->bin.op == ASSIGN_V_OP || e->bin.op == ASSIGN_GEN_OP) &&
           PlaceSymbol(e->bin.left) && PlaceSymbol(e->bin.right) &&
           PlaceSymbol(e->bin.left) != PlaceSymbol(e->bin.right);
} // IsPlaceCopy

typedef struct SymbolUse_Rec {
    Symbol *symb;
    int named, assigned;
} SymbolUse;

static expr *CountSymbolUse(expr *fExpr, void *arg1, int arg2)
{
    SymbolUse *lUse = (SymbolUse *) arg1;

    if (fExpr->common.kind == SYMB_N && fExpr->sym.symbol == lUse->symb)
        lUse->named++;
    else if (fExpr->common.kind != SYMB_N && AssignedSymbol(fExpr) == lUse->symb)
        lUse->assigned++;
    return fExpr;
} // CountSymbolUse

static SymbolUse UseOfSymbol(Symbol *fSymb, stmt *fStmt)
{
    SymbolUse lUse;

    lUse.symb = fSymb;
    lUse.named = lUse.assigned = 0;
    PostApplyToExpressions(CountSymbolUse, fStmt, &lUse, 0);
    return lUse;
} // UseOfSymbol

/* A lookup or a derivative: *arg1 set. */

static expr *FindDerivatives(expr *fExpr, void *arg1, int arg2)
{
    const char *lName;

    if (fExpr->common.kind == SYMB_N) {
        if (GetBase(fExpr->sym.symbol->type) >= TYPE_BASE_FIRST_USER)
            *(int *) arg1 = 1;          // a sampler
        if (fExpr->sym.symbol->kind == FUNCTION_S) {
            lName = GetAtomString(atable, fExpr->sym.symbol->name);
            if (!strcmp(lName, "ddx") || !strcmp(lName, "ddy"))
                *(int *) arg1 = 1;
        }
    }
    return fExpr;
} // FindDerivatives

/* The last if fStmt and the blocks in it hold that is to be a branch, or NULL. */

static stmt *FindPixelIf(stmt *fStmt)
{
    stmt *lIf = NULL, *lStmt;
    int n;

    for (; fStmt; fStmt = fStmt->commonst.next) {
        if (fStmt->commonst.kind == BLOCK_STMT) {
            if ((lStmt = FindPixelIf(fStmt->blockst.body)) != NULL)
                lIf = lStmt;
        } else if (fStmt->commonst.kind == IF_STMT && !fStmt->ifst.elsestmt) {
            n = 0;
            if (!(IsUniformCond(fStmt->ifst.cond, &n) && n) &&
                StmtWork(fStmt->ifst.thenstmt, 0, MIN_PIXEL_BRANCH_WORK) >= MIN_PIXEL_BRANCH_WORK)
                lIf = fStmt;
        }
    }
    return lIf;
} // FindPixelIf

/* An assignment to a variable that an if's condition names: arg1->found set. */

typedef struct CondWrites_Rec {
    stmt *ifs;                  // an if, its condition alone counts
    int found;
} CondWrites;

static expr *FindCondWrites(expr *fExpr, void *arg1, int arg2)
{
    CondWrites *lWrites = (CondWrites *) arg1;
    Symbol *lSymb = fExpr->common.kind == SYMB_N ? NULL : AssignedSymbol(fExpr);
    SymbolUse lUse;

    if (lSymb && !lWrites->found) {
        lUse.symb = lSymb;
        lUse.named = lUse.assigned = 0;
        PostApplyToNodes(CountSymbolUse, lWrites->ifs->ifst.cond, &lUse, 0);
        lWrites->found = lUse.named > 0;
    }
    return fExpr;
} // FindCondWrites

/* Any assignment: *arg1 set. */

static expr *FindAssignment(expr *fExpr, void *arg1, int arg2)
{
    if (fExpr->common.kind != SYMB_N && AssignedSymbol(fExpr))
        *(int *) arg1 = 1;
    return fExpr;
} // FindAssignment

/*
 * PixelIfGroup() - The ifs in front of fIf, directly one after the other, that can be skipped together
 *         with it: put into one if on any of their conditions.  Returns that, or NULL.
 */

static stmt *PixelIfGroup(stmt **fList, stmt *fIf)
{
    stmt **lLink, **lFirst = NULL, *lGroup, *lStmt, *lNext;
    CondWrites lWrites;
    expr *lCond;
    int n, lAssigns;

    for (lLink = fList; *lLink != fIf; lLink = &lStmt->commonst.next) {
        lStmt = *lLink;
        n = lAssigns = 0;
        if (lStmt->commonst.kind != IF_STMT || lStmt->ifst.elsestmt ||
            (IsUniformCond(lStmt->ifst.cond, &n) && n) ||
            StmtWork(lStmt->ifst.thenstmt, 0, MIN_PIXEL_BRANCH_WORK) < MIN_PIXEL_BRANCH_WORK) {
            lFirst = NULL;
            continue;
        }
        if (!lFirst)
            lFirst = lLink;
        // (one that changes a later condition can't be in the group, nor those before it)
        for (lNext = lStmt->commonst.next; lNext && lNext->commonst.kind == IF_STMT; lNext = lNext->commonst.next) {
            lWrites.ifs = lNext;
            lWrites.found = 0;
            PostApplyToExpressions(FindCondWrites, lStmt->ifst.thenstmt, &lWrites, 0);
            lAssigns |= lWrites.found;
            if (lNext == fIf)
                break;
        }
        PostApplyToNodes(FindAssignment, lStmt->ifst.cond, &lAssigns, 0);
        if (lAssigns)
            lFirst = NULL;
    }
    if (!lFirst)
        return NULL;
    lAssigns = 0;
    PostApplyToNodes(FindAssignment, fIf->ifst.cond, &lAssigns, 0);
    if (lAssigns)
        return NULL;
    lCond = DupExpr((*lFirst)->ifst.cond);
    for (lStmt = *lFirst; lStmt != fIf; ) {
        lStmt = lStmt->commonst.next;
        lCond = (expr *) NewBinopSubNode(BOR_OP, SUBOP__(TYPE_BASE_BOOLEAN), lCond, DupExpr(lStmt->ifst.cond));
        lCond->bin.type = BooleanType;
    }
    lGroup = (stmt *) NewIfStmt(&fIf->commonst.loc, lCond, *lFirst, NULL);
    lGroup->commonst.next = fIf->commonst.next;
    fIf->commonst.next = NULL;
    *lFirst = lGroup;
    return lGroup;
} // PixelIfGroup

static stmt **EndOfStatements(stmt **fList)
{
    while (*fList)
        fList = &(*fList)->commonst.next;
    return fList;
} // EndOfStatements

/* The statements of blocks in place of the blocks. */

static stmt *DissolveBlocks(stmt *fStmt)
{
    stmt *lHead = NULL, **lEnd = &lHead, *lNext;

    for (; fStmt; fStmt = lNext) {
        lNext = fStmt->commonst.next;
        if (fStmt->commonst.kind == BLOCK_STMT) {
            *lEnd = DissolveBlocks(fStmt->blockst.body);
        } else {
            *lEnd = fStmt;
            fStmt->commonst.next = NULL;
        }
        lEnd = EndOfStatements(lEnd);
    }
    return lHead;
} // DissolveBlocks

/* The variables the tail assigns to are marked, other than the program's inputs and outputs; then those
   also named before it are not any more; the others get a name of their own in its copy. */

static expr *MarkTailVariables(expr *fExpr, void *arg1, int arg2)
{
    Symbol *lSymb = fExpr->common.kind == SYMB_N ? NULL : AssignedSymbol(fExpr);

    if (lSymb && strcmp(GetAtomString(atable, lSymb->name), "$vin") && strcmp(GetAtomString(atable, lSymb->name), "$vout"))
        lSymb->tempptr = &lTailMark;
    return fExpr;
} // MarkTailVariables

static expr *UnmarkVariable(expr *fExpr, void *arg1, int arg2)
{
    if (fExpr->common.kind == SYMB_N && fExpr->sym.symbol->tempptr == &lTailMark)
        fExpr->sym.symbol->tempptr = NULL;
    return fExpr;
} // UnmarkVariable

typedef struct TailNames_Rec {
    Scope *scope;
    SymbolList *list;           // the variables replaced
    int n;
} TailNames;

static expr *RenameTailVariable(expr *fExpr, void *arg1, int arg2)
{
    TailNames *lNames = (TailNames *) arg1;
    SymbolList *lList;
    Symbol *lSymb;
    Type *lType;

    if (fExpr->common.kind != SYMB_N || fExpr->sym.op != VARIABLE_OP)
        return fExpr;
    lSymb = fExpr->sym.symbol;
    if (lSymb->tempptr == &lTailMark) {
        lList = (SymbolList *) mem_Alloc(lNames->scope->pool, sizeof(SymbolList));
        lList->symb = lSymb;
        lList->next = lNames->list;
        lNames->list = lList;
        lSymb->tempptr = DefineVar(&lSymb->loc, lNames->scope, GetNumberedAtom("$tail", ++lNames->n, 4, '\0'), lSymb->type);
    } else {
        for (lList = lNames->list; lList && lList->symb != lSymb; lList = lList->next)
            ;
        if (!lList)
            return fExpr;
    }
    lType = fExpr->common.type;
    fExpr = GenSymb((Symbol *) lSymb->tempptr);
    fExpr->common.type = lType;
    return fExpr;
} // RenameTailVariable

/* Reads of x after "x = y": y instead (arg1: that statement's expression). */

static expr *ReadCopiedPlace(expr *fExpr, void *arg1, int arg2)
{
    expr *lCopy = (expr *) arg1;

    return PlaceSymbol(fExpr) && IsSameCond(fExpr, lCopy->bin.left) ? DupExpr(lCopy->bin.right) : fExpr;
} // ReadCopiedPlace

/* Takes the copies the tail reads, made before fIf and not touched from there on to it, out of *fList. */

static stmt *TakeTailCopies(stmt **fList, stmt *fIf, stmt *fTail)
{
    stmt *lCopies = NULL, **lEnd = &lCopies, *lStmt, *lOther, *lNext, *lBody = fIf->ifst.thenstmt;
    SymbolUse lTo, lFrom;
    expr *lExpr;

    fIf->ifst.thenstmt = NULL;  // (only the condition counts)
    while ((lStmt = *fList) != fIf) {
        lNext = lStmt->commonst.next;
        if (IsPlaceCopy(lStmt)) {
            lExpr = lStmt->exprst.exp;
            lTo = UseOfSymbol(PlaceSymbol(lExpr->bin.left), fTail);
            if (lTo.named) {
                lTo = UseOfSymbol(lTo.symb, lNext);
                lFrom = UseOfSymbol(PlaceSymbol(lExpr->bin.right), lNext);
                // copies to other elements of the array don't count
                for (lOther = lNext; lOther != fIf; lOther = lOther->commonst.next) {
                    if (IsPlaceCopy(lOther) && PlaceSymbol(lOther->exprst.exp->bin.left) == lTo.symb &&
                        !IsSameCond(lOther->exprst.exp->bin.left, lExpr->bin.left) &&
                        lOther->exprst.exp->bin.left->common.kind == BINARY_N && lExpr->bin.left->common.kind == BINARY_N) {
                        lTo.named--;
                        lTo.assigned--;
                    }
                }
                if (!lTo.named && !lTo.assigned && !lFrom.assigned) {
                    *fList = lNext;
                    lStmt->commonst.next = NULL;
                    *lEnd = lStmt;
                    lEnd = &lStmt->commonst.next;
                    continue;
                }
            }
        }
        fList = &lStmt->commonst.next;
    }
    fIf->ifst.thenstmt = lBody;
    return lCopies;
} // TakeTailCopies

/* fBefore: the program around fStmt, the long side of another such if in it; else NULL. */

static stmt *BranchPixelIf(Scope *fScope, stmt *fStmt, stmt *fBefore)
{
    static int lnTails;
    stmt *lIf, *lGroup = NULL, *lTail, *lShort, *lCopies, *lHead, *lStmt, *lOther, **lLink;
    TailNames lNames;
    Symbol *lSymb;
    expr *lCopy;
    int lFound = 0;

    if (!(lIf = FindPixelIf(fStmt)))
        return fStmt;
    PostApplyToExpressions(FindDerivatives, lIf->ifst.thenstmt, &lFound, 0);
    if (lFound)
        return fStmt;
    fStmt = DissolveBlocks(fStmt);
    lTail = lIf->commonst.next;
    PostApplyToExpressions(FindDerivatives, lTail, &lFound, 0);
    if (lFound || StmtWork(lTail, 0, MAX_PIXEL_BRANCH_TAIL + 1) > MAX_PIXEL_BRANCH_TAIL)
        return fStmt;

    if (!fBefore) {
        lFlatStatements = DuplicateStatementTree(fStmt);
        PixelIfBranches = 1;
        lnTails = 0;
        if ((lGroup = PixelIfGroup(&fStmt, lIf)) != NULL) {
            lFound = 0;
            PostApplyToExpressions(FindDerivatives, lGroup->ifst.thenstmt, &lFound, 0);
            if (lFound) {
                fStmt = DuplicateStatementTree(lFlatStatements);
                lIf = FindPixelIf(fStmt);
                lTail = lIf->commonst.next;
                lGroup = NULL;
            } else {
                lIf = lGroup;
            }
        }
    }
    lIf->commonst.next = NULL;
    lShort = DuplicateStatementTree(lTail);
    PostApplyToExpressions(MarkTailVariables, lTail, NULL, 0);
    PostApplyToExpressions(UnmarkVariable, fStmt, NULL, 0);
    PostApplyToExpressions(UnmarkVariable, fBefore, NULL, 0);
    lNames.scope = fScope;
    lNames.list = NULL;
    lNames.n = lnTails;
    PostApplyToExpressions(RenameTailVariable, lShort, &lNames, 0);
    lnTails = lNames.n;
    lCopies = TakeTailCopies(&fStmt, lIf, lTail);

    // The short branch reads the copies' sources, where nothing assigns to either later; the copies nothing
    // reads any more are dropped: variables both branches assign to are harder to keep in few registers
    lHead = DuplicateStatementTree(lCopies);
    for (lStmt = lHead; lStmt; lStmt = lStmt->commonst.next) {
        lCopy = lStmt->exprst.exp;
        lSymb = PlaceSymbol(lCopy->bin.right);
        if (UseOfSymbol(PlaceSymbol(lCopy->bin.left), lShort).assigned || UseOfSymbol(lSymb, lShort).assigned ||
            UseOfSymbol(lSymb, lStmt->commonst.next).assigned)
            continue;
        PostApplyToExpressions(ReadCopiedPlace, lShort, lCopy, 0);
        for (lOther = lStmt->commonst.next; lOther; lOther = lOther->commonst.next)
            if (IsSameCond(lOther->exprst.exp->bin.right, lCopy->bin.left))
                lOther->exprst.exp->bin.right = DupExpr(lCopy->bin.right);
    }
    for (lLink = &lHead; (lStmt = *lLink) != NULL; ) {
        lSymb = PlaceSymbol(lStmt->exprst.exp->bin.left);
        lFound = UseOfSymbol(lSymb, lShort).named;
        for (lOther = lStmt->commonst.next; lOther && !lFound; lOther = lOther->commonst.next)
            lFound = PlaceSymbol(lOther->exprst.exp->bin.right) == lSymb;
        if (lFound)
            lLink = &lStmt->commonst.next;
        else
            *lLink = lStmt->commonst.next;
    }
    *lLink = lShort;
    *EndOfStatements(&lCopies) = lIf->ifst.thenstmt;
    *EndOfStatements(&lCopies) = lTail;
    lIf->ifst.thenstmt = lHead;
    lIf->ifst.cond = GenBoolNot(lIf->ifst.cond);
    if (fBefore) {
        lInnerPixelIf = lIf;
    } else {
        lPixelIf = lIf;
        if (lGroup)
            lCopies = BranchPixelIf(fScope, lCopies, fStmt);
    }
    lIf->ifst.elsestmt = lCopies;
    return fStmt;
} // BranchPixelIf

/* Is this if one of them, and to stay a branch? */

static int IsBranchingUniformIf(stmt *fStmt)
{
    int ii;

    if (fStmt == lPixelIf || (lInnerPixelIf && fStmt == lInnerPixelIf))
        return 1;
    for (ii = 0; ii < lnUniformIfs; ii++)
        if (lUniformIfs[ii].ifstmt == fStmt)
            return !lUniformIfs[ii].flatten;
    return 0;
} // IsBranchingUniformIf

/*
 * CheckJumps() - Report break and continue statements outside of loops.
 *
 */

static void CheckJumps(stmt *fStmt, int InLoop)
{
    for (; fStmt; fStmt = fStmt->commonst.next) {
        switch (fStmt->commonst.kind) {
        case BREAK_STMT:
        case CONTINUE_STMT:
            if (!InLoop)
                SemanticError(&fStmt->commonst.loc, ERROR_S_JUMP_OUTSIDE_LOOP,
                              fStmt->commonst.kind == BREAK_STMT ? "break" : "continue");
            break;
        case WHILE_STMT:
        case DO_STMT:
            CheckJumps(fStmt->whilest.body, 1);
            break;
        case FOR_STMT:
            CheckJumps(fStmt->forst.body, 1);
            break;
        case IF_STMT:
            CheckJumps(fStmt->ifst.thenstmt, InLoop);
            CheckJumps(fStmt->ifst.elsestmt, InLoop);
            break;
        case BLOCK_STMT:
            CheckJumps(fStmt->blockst.body, InLoop);
            break;
        default:
            break;
        }
    }
} // CheckJumps

static stmt *FlattenIfStatementsStmt(stmt *fStmt, void *arg1, int flevel)
{
#define IF_ROOT "$if"
#define IF_ROOT_E "$iflocal"

    stmt *rStmt, *lStmt, *nStmt;
    expr *eExpr, *lExpr, *rExpr, *ifvar, *nExpr, *mExpr, *tExpr;
    int level, lop, lsubop, nop, nsubop, vname, mask, len, base, ii;
    FlattenIf *lFlatten;
    Symbol *lSymbTotal, *lSymbLocal, *ifSymbTotalSave, *ifSymbParentSave;
    StmtList lStatements;
    Type *lType;

    if (fStmt) {
        lFlatten = (FlattenIf *) arg1;
        level = flevel >= 0 ? flevel : -flevel;
        switch (fStmt->commonst.kind) {
        case IF_STMT:
            if (level == 0 && (IsBranchingUniformIf(fStmt) || NeedsBranch(fStmt->ifst.thenstmt) || NeedsBranch(fStmt->ifst.elsestmt) ||
                               (lBranchNestedIfs && (HasIf(fStmt->ifst.thenstmt) || HasIf(fStmt->ifst.elsestmt)) &&
                                !IsLoopIf(fStmt)) ||
                               (lBranchSelects && (HasSelect(fStmt->ifst.thenstmt) || HasSelect(fStmt->ifst.elsestmt))))) {
                // Stays an if statement; ifs inside it are flattened on their own:
                rStmt = fStmt;
                break;
            }
            
            // Find $if1 variable(s) for this level:

            if (level == 0)
                lFlatten->top = ++lFlatten->ntop;
            vname = lIfAtom(IF_ROOT, level + 1, lFlatten->top);
            lSymbTotal = LookUpSymbol(lFlatten->funScope, vname);
            if (!lSymbTotal) {
                lSymbTotal = DefineVar(&fStmt->commonst.loc, lFlatten->funScope, vname, BooleanType);
            }
            if (level > 0) {
                vname = lIfAtom(IF_ROOT_E, level + 1, lFlatten->top);
                lSymbLocal = LookUpSymbol(lFlatten->funScope, vname);
                if (!lSymbLocal) {
                    lSymbLocal = DefineVar(&fStmt->commonst.loc, lFlatten->funScope, vname, BooleanType);
                }
            } else {
                lSymbLocal = lSymbTotal;
            }

            // Create assignment statement for local expression:

            lStatements.first = NULL;
            lStatements.last = NULL;
            lExpr = GenSymb(lSymbLocal);
            lExpr = GenBoolAssign(lExpr, fStmt->ifst.cond);
            lStmt = (stmt *) NewExprStmt(&fStmt->commonst.loc, lExpr);
            AppendStatements(&lStatements, lStmt);

            ifSymbTotalSave = lFlatten->ifSymbTotal;
            ifSymbParentSave = lFlatten->ifSymbParent;
            lFlatten->ifSymbParent = lFlatten->ifSymbLocal;
            lFlatten->ifSymbLocal = lSymbLocal;
            lFlatten->ifSymbTotal = lSymbTotal;

            // Compute effective Boolean expression if necessary:

            if (level > 0) {
                // The enclosing if's combined condition ($if1 && $ife2 for an if three deep), not its own:
                lExpr = GenSymb(ifSymbTotalSave);
                if (flevel == -1) {
                    // Top level if's don't create a negated value:
                    lExpr = GenBoolNot(lExpr);
                }
                rExpr = GenSymb(lSymbLocal);
                rExpr = GenBoolAnd(lExpr, rExpr);
                lExpr = GenSymb(lFlatten->ifSymbTotal);
                lExpr = GenBoolAssign(lExpr, rExpr);
                lStmt = (stmt *) NewExprStmt(&fStmt->commonst.loc, lExpr);
                AppendStatements(&lStatements, lStmt);
            }

            // Walk sub-statements and transform assignments into conditional assignments:

            lStmt = fStmt->ifst.thenstmt;
            fStmt->ifst.thenstmt = NULL;
            while (lStmt) {
                nStmt = lStmt->commonst.next;
                lStmt->commonst.next = NULL;
                lStmt = FlattenIfStatementsStmt(lStmt, arg1, level + 1);
                AppendStatements(&lStatements, lStmt);
                lStmt = nStmt;
            }
            if (fStmt->ifst.elsestmt) {

                // Compute effective Boolean expression if necessary:

                if (level > 0) {
                    lExpr = GenSymb(ifSymbTotalSave);
                    if (flevel == -1)
                        lExpr = GenBoolNot(lExpr);
                    rExpr = GenSymb(lSymbLocal);
                    rExpr = GenBoolNot(rExpr);
                    rExpr = GenBoolAnd(lExpr, rExpr);
                    lExpr = GenSymb(lFlatten->ifSymbTotal);
                    lExpr = GenBoolAssign(lExpr, rExpr);
                    lStmt = (stmt *) NewExprStmt(&fStmt->commonst.loc, lExpr);
                    AppendStatements(&lStatements, lStmt);
                }
                lStmt = fStmt->ifst.elsestmt;
                fStmt->ifst.elsestmt = NULL;
                while (lStmt) {
                    nStmt = lStmt->commonst.next;
                    lStmt->commonst.next = NULL;
                    lStmt = FlattenIfStatementsStmt(lStmt, arg1, -(level + 1));
                    AppendStatements(&lStatements, lStmt);
                    lStmt = nStmt;
                }
            }
            lFlatten->ifSymbTotal = ifSymbTotalSave;
            lFlatten->ifSymbLocal = lFlatten->ifSymbParent;
            lFlatten->ifSymbParent = ifSymbParentSave;
            rStmt = lStatements.first;
            break;
        case EXPR_STMT:
            if (level > 0) {
                eExpr = fStmt->exprst.exp;
                if (IsAssignSVOp(eExpr)) {
                    lExpr = eExpr->bin.left;
                    rExpr = eExpr->bin.right;
                    lop = eExpr->bin.op;
                    lsubop = eExpr->bin.subop;
                    lType = eExpr->bin.type;
                    ifvar = GenSymb(lFlatten->ifSymbTotal);
                    if (flevel == -1)
                        ifvar = GenBoolNot(ifvar);
                    if (lop == ASSIGN_MASKED_KV_OP) {
                        mask = SUBOP_GET_MASK(lsubop);
                        len = SUBOP_GET_S(lsubop);
                        base = SUBOP_GET_T(lsubop);
                        // Create vector of $if/FALSE values:
                        mExpr = NULL;
                        for (ii = 0; ii < len; ii++) {
                            if (mask & 1) {
                                tExpr = GenSymb(lFlatten->ifSymbTotal);
                            } else {
                                tExpr = GenBoolConst(0);
                            }
                            mExpr = GenExprList(mExpr, tExpr, BooleanType);
                            mask >>= 1;
                        }
                        ifvar = (expr *) NewUnopSubNode(VECTOR_V_OP, SUBOP_V(len, TYPE_BASE_BOOLEAN), mExpr);
                        ifvar->un.type = GetStandardType(TYPE_BASE_BOOLEAN, len, 0);
                        nop = ASSIGN_COND_V_OP;
                        nsubop = SUBOP_V(len, base);
                    } else {
                        // Normal assign.  Convert it to simple conditional assignment:
                        switch (lop) {
                        case ASSIGN_OP:
                            nop = ASSIGN_COND_OP;
                            nsubop = lsubop;
                            break;
                        case ASSIGN_V_OP:
                            nop = ASSIGN_COND_SV_OP;
                            nsubop = lsubop;
                            break;
                        case ASSIGN_GEN_OP:
                            nop = ASSIGN_COND_GEN_OP;
                            nsubop = lsubop;
                            break;
                        default:
                            assert(0);
                            break;
                        }
                    }
                    nExpr = (expr *) NewTriopSubNode(nop, nsubop, lExpr, ifvar, rExpr);
                    nExpr->tri.type = lType;
                    fStmt->exprst.exp = nExpr;
                    rStmt = fStmt;
                } else if (IsAssignCondSVOp(eExpr)) {
                    switch (eExpr->tri.op) {
                    case ASSIGN_COND_OP:
                    case ASSIGN_COND_SV_OP:
                    case ASSIGN_COND_GEN_OP:
                        ifvar = GenSymb(lFlatten->ifSymbTotal);
                        if (flevel == -1)
                            ifvar = GenBoolNot(ifvar);
                        eExpr->tri.arg2 = GenBoolAnd(eExpr->tri.arg2, ifvar);
                        break;
                    case ASSIGN_COND_V_OP:
                        lsubop = eExpr->tri.subop;
                        len = SUBOP_GET_S(lsubop);
                        // Create vector of $if values:
                        mExpr = NULL;
                        for (ii = 0; ii < len; ii++) {
                            tExpr = GenSymb(lFlatten->ifSymbTotal);
                            if (flevel == -1)
                                tExpr = GenBoolNot(tExpr);
                            mExpr = GenExprList(mExpr, tExpr, BooleanType);
                        }
                        ifvar = (expr *) NewUnopSubNode(VECTOR_V_OP, SUBOP_V(len, TYPE_BASE_BOOLEAN), mExpr);
                        ifvar->un.type = GetStandardType(TYPE_BASE_BOOLEAN, len, 0);
                        eExpr->tri.arg2 = GenBoolAndVec(eExpr->tri.arg2, ifvar, len);
                        break;
                    default:
                        assert(0);
                        break;
                    }
                    rStmt = fStmt;
                } else {
                    rStmt = fStmt;
                }
            } else {
                rStmt = fStmt;
            }
            break;
        case BLOCK_STMT:
            if (level > 0) {
                lStatements.first = NULL;
                lStatements.last = NULL;
                lStmt = fStmt->blockst.body;
                while (lStmt) {
                    nStmt = lStmt->commonst.next;
                    lStmt->commonst.next = NULL;
                    lStmt = FlattenIfStatementsStmt(lStmt, arg1, flevel);
                    AppendStatements(&lStatements, lStmt);
                    lStmt = nStmt;
                }
                rStmt = lStatements.first;
            } else {
                rStmt = fStmt;
            }
            break;
        case DISCARD_STMT:
            if (level > 0) {
                ifvar = GenSymb(lFlatten->ifSymbTotal);
                if (flevel == -1)
                    ifvar = GenBoolNot(ifvar);
                if (fStmt->discardst.cond->un.arg) {
                    lType = fStmt->discardst.cond->common.type;
                    if (IsVector(lType, &len)) {
                        ifvar = GenBoolSmear(ifvar, len);
                        ifvar = GenBoolAndVec(ifvar, fStmt->discardst.cond->un.arg, len);
                    } else {
                        ifvar = GenBoolAnd(ifvar, fStmt->discardst.cond->un.arg);
                    }
                }
                fStmt->discardst.cond->un.arg = ifvar;
            }
            rStmt = fStmt;
            break;
        default:
            rStmt = fStmt;
            break;
        }
    } else {
        rStmt = fStmt;
    }
    return rStmt;
} // FlattenIfStatementsStmt

/*
 * ResolveSelects() - Tests in a chain of "?:" that others decide:
 *
 *             y < 0.2 ? a : y < 0.4 ? b : y < 0.6 ? b : c     ->  y < 0.2 ? a : y < 0.6 ? b : c
 *             y < 0.5 ? (y < 0.7 ? a : b) : c                 ->  y < 0.5 ? a : c
 */

typedef struct KnownTest_Rec {
    struct KnownTest_Rec *outer;
    expr *cond;
    int value;
} KnownTest;

typedef struct ConstCompare_Rec {
    expr *arg;
    float limit;
    int less;                   // arg < limit, else arg > limit
    int equal;                  // or equal
} ConstCompare;

static int IsConstCompare(expr *e, ConstCompare *fComp)
{
    expr *lLimit;

    if (e->common.kind != BINARY_N)
        return 0;
    switch (e->bin.op) {
    case LT_OP: fComp->less = 1; fComp->equal = 0; break;
    case LE_OP: fComp->less = 1; fComp->equal = 1; break;
    case GT_OP: fComp->less = 0; fComp->equal = 0; break;
    case GE_OP: fComp->less = 0; fComp->equal = 1; break;
    default: return 0;
    }
    fComp->arg = e->bin.left;
    lLimit = e->bin.right;
    if (fComp->arg->common.kind == CONST_N) {
        fComp->arg = e->bin.right;
        lLimit = e->bin.left;
        fComp->less = !fComp->less;
    }
    if (lLimit->common.kind != CONST_N)
        return 0;
    switch (lLimit->co.op) {
    case FCONST_OP: case HCONST_OP: case XCONST_OP:
        fComp->limit = lLimit->co.val[0].f;
        return 1;
    case ICONST_OP:
        fComp->limit = (float) lLimit->co.val[0].i;
        return fComp->limit < 1e6f && fComp->limit > -1e6f;
    default:
        return 0;
    }
} // IsConstCompare

/* Is b decided where a is true: 1 if it is true, 0 if it is false, -1 if that isn't known.  Limits that
   differ may be the same once rounded: "x <= 1.0" doesn't make "x < 1.0001" true.  Nothing follows
   from a being false other than by this, the value may be a NaN. */

static int DecidedBy(expr *a, expr *b)
{
    ConstCompare ca, cb;

    if (IsSameCond(a, b))
        return 1;
    if (!IsConstCompare(a, &ca) || !IsConstCompare(b, &cb) || !IsSameCond(ca.arg, cb.arg))
        return -1;
    if (ca.less == cb.less) {
        if (ca.equal && !cb.equal)
            return -1;
        return (ca.less ? ca.limit <= cb.limit : ca.limit >= cb.limit) ? 1 : -1;
    }
    if (ca.equal && cb.equal)
        return -1;
    return (ca.less ? ca.limit <= cb.limit : ca.limit >= cb.limit) ? 0 : -1;
} // DecidedBy

/* The same where a's value is known. */

static int DecidedByTest(expr *a, int value, expr *b)
{
    if (value)
        return DecidedBy(a, b);
    return DecidedBy(b, a) == 1 ? 0 : -1;
} // DecidedByTest

static int IsScalarSelect(expr *e)
{
    return e->common.kind == TRINARY_N && (e->tri.op == COND_OP || e->tri.op == COND_SV_OP);
} // IsScalarSelect

/* What a chain of selects gives where cond has this value. */

static expr *SelectedBy(expr *e, expr *cond, int value)
{
    int n;

    while (IsScalarSelect(e) && (n = DecidedByTest(cond, value, e->tri.arg1)) >= 0)
        e = n ? e->tri.arg2 : e->tri.arg3;
    return e;
} // SelectedBy

static expr *SimplifySelect(expr *e)
{
    expr *lInner;

    // a test both answers of which the other side gives as well
    if (IsSameCond(e->tri.arg2, SelectedBy(e->tri.arg3, e->tri.arg1, 1)))
        return e->tri.arg3;
    if (IsSameCond(e->tri.arg3, SelectedBy(e->tri.arg2, e->tri.arg1, 0)))
        return e->tri.arg2;
    // one inside that is true only where this one is goes in front
    lInner = e->tri.arg2;
    if (IsScalarSelect(lInner) && DecidedBy(lInner->tri.arg1, e->tri.arg1) == 1) {
        e->tri.arg2 = lInner->tri.arg3;
        lInner->tri.arg3 = SimplifySelect(e);
        return SimplifySelect(lInner);
    }
    return e;
} // SimplifySelect

static expr *ResolveSelectsExpr(expr *e, KnownTest *fKnown)
{
    KnownTest lKnown, *k;
    int n;

    if (!e)
        return NULL;
    switch (e->common.kind) {
    case UNARY_N:
        e->un.arg = ResolveSelectsExpr(e->un.arg, fKnown);
        break;
    case BINARY_N:
        e->bin.left = ResolveSelectsExpr(e->bin.left, fKnown);
        e->bin.right = ResolveSelectsExpr(e->bin.right, fKnown);
        break;
    case TRINARY_N:
        e->tri.arg1 = ResolveSelectsExpr(e->tri.arg1, fKnown);
        if (!IsScalarSelect(e)) {
            e->tri.arg2 = ResolveSelectsExpr(e->tri.arg2, fKnown);
            e->tri.arg3 = ResolveSelectsExpr(e->tri.arg3, fKnown);
            break;
        }
        for (k = fKnown; k; k = k->outer)
            if ((n = DecidedByTest(k->cond, k->value, e->tri.arg1)) >= 0)
                return ResolveSelectsExpr(n ? e->tri.arg2 : e->tri.arg3, fKnown);
        lKnown.outer = fKnown;
        lKnown.cond = e->tri.arg1;
        lKnown.value = 1;
        e->tri.arg2 = ResolveSelectsExpr(e->tri.arg2, &lKnown);
        lKnown.value = 0;
        e->tri.arg3 = ResolveSelectsExpr(e->tri.arg3, &lKnown);
        return SimplifySelect(e);
    default:
        break;
    }
    return e;
} // ResolveSelectsExpr

static expr *ResolveSelects(expr *fExpr, void *arg1, int arg2)
{
    expr **lValue = &fExpr;
    int lAssigns = 0;

    if (fExpr->common.kind == BINARY_N && IsAssignSVOp(fExpr))
        lValue = &fExpr->bin.right;
    else if (fExpr->common.kind == TRINARY_N && IsAssignCondSVOp(fExpr))
        lValue = &fExpr->tri.arg3;
    if (HasSelectExpr(*lValue)) {
        PostApplyToNodes(FindAssignment, *lValue, &lAssigns, 0);
        if (!lAssigns)
            *lValue = ResolveSelectsExpr(*lValue, NULL);
    }
    return fExpr;
} // ResolveSelects

/*
 * FlattenIfStatements() - Convert if statements into conditional assignments.
 *  
 */

static stmt *FlattenIfStatements(Scope *fScope, stmt *fStmt, int fBranchPixelIf)
{
    FlattenIf lFlatten;
    stmt *lStmt;

    lFlatten.funScope = fScope;
    lFlatten.ifSymbTotal = NULL;
    lFlatten.ifSymbParent = NULL;
    lFlatten.ifSymbLocal = NULL;
    lFlatten.top = lFlatten.ntop = 0;
    lnLoopIfs = 0;
    if (lBranchNestedIfs)
        FindLoopIfs(fStmt, 0);
    lnUniformIfs = 0;
    lPixelIf = lInnerPixelIf = NULL;
    if (fBranchPixelIf)
        PixelIfBranches = 0;
    if (lBranchUniformIfs) {
        lnWrittenUniforms = 0;
        PostApplyToExpressions(FindWrittenUniforms, fStmt, NULL, 0);
        ResolveKnownIfs(fStmt, NULL);
        if (fBranchPixelIf)
            fStmt = BranchPixelIf(fScope, fStmt, NULL);
        FindUniformIfs(fStmt);
        if (fBranchPixelIf && !lPixelIf && BranchPixelElse(fStmt, 0)) {
            lFlatStatements = DuplicateStatementTree(fStmt);
            PixelIfBranches = 1;
        }
    }
    FindFlattenedUniformIfs();
    lStmt = PreApplyToStatements(FlattenIfStatementsStmt, fStmt, &lFlatten, 0);
    lnLoopIfs = lnUniformIfs = 0;
    lPixelIf = lInnerPixelIf = NULL;
    return lStmt;
} // FlattenIfStatements

///////////////////////////////////////////////////////////////////////////////////////////////
/////////////////////////////////// Output Support Functions //////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * lOutputVendorVersion() - Output vendor and profile version.
 *
 */

static void lOutputVendorVersion(FILE *out, slHAL *fHAL)
{

    // 1. Profile:

    fprintf(out, "%svendor %s\n", fHAL->comment, fHAL->vendor);

    // 2. Program:

    fprintf(out, "%sversion %s\n", fHAL->comment, fHAL->version);

} // lOutputVendorVersion

static void lPrintUniformVariableDescription(FILE *out, const char *symbolName, Type *fType,
                                             Binding *fBind, int bindOffset,
                                             const char *semanticName, int paramNo)
{
    char str1[100], str2[100], newSymbolName[1024], newSemanticName[1024];
    int category, len, len2, ii;
    Symbol *lSymb;

    category = GetCategory(fType);
    switch (category) {
    case TYPE_CATEGORY_SCALAR:
    case TYPE_CATEGORY_ARRAY:
        if (IsScalar(fType) || IsVector(fType, &len) || IsMatrix(fType, &len, &len2)) {
            FormatTypeStringRT(str1, sizeof(str1), str2, sizeof(str1), fType, 1);
            fprintf(out, "%svar %s ", Cg->theHAL->comment, str1);
            fprintf(out, "%s%s : %s", symbolName, str2, semanticName);
            if (fBind) {
                switch (fBind->none.kind) {
                case BK_REGARRAY:
                    fprintf(out, " : %s[%d]", GetAtomString(atable, fBind->reg.rname),
                            fBind->reg.regno + bindOffset);
                    ii = GetQuadRegSize(fType);
                    if (ii > 1)
                        fprintf(out, ", %d", ii);
                    break;
                case BK_TEXUNIT:
                    if (fBind->texunit.unitno >= 0)
                        fprintf(out, " : texunit %d", fBind->texunit.unitno);
                    else
                        fprintf(out, " : ");    // unbound: the program does not read it
                    break;
                case BK_NONE:
                    fprintf(out, " : ");
                    break;
                default:
                    fprintf(out, " : %s", "?????");
                    break;
                }
            } else {
                // No binding
                fprintf(out, " : ");
            }
            fprintf(out, " : %d : %d", paramNo, 1);
            fprintf(out, "\n");
        } else {
            for (ii = 0; ii < fType->arr.numels; ii++) {
                sprintf(newSymbolName, "%s[%d]", symbolName, ii);
                if (semanticName && semanticName[0] != '\0') {
                    sprintf(newSemanticName, "%s[%d]", semanticName, ii);
                } else {
                    newSemanticName[0] = '\0';
                }
                lPrintUniformVariableDescription(out, newSymbolName, fType->arr.eltype, fBind,
                        bindOffset, newSemanticName, paramNo);
                bindOffset += GetQuadRegSize(fType->arr.eltype);
            }
        }
        break;
    case TYPE_CATEGORY_STRUCT:
        lSymb = fType->str.members->symbols;
        while (lSymb) {
            sprintf(newSymbolName, "%s.%s", symbolName, GetAtomString(atable, lSymb->name));
            if (semanticName && semanticName[0] != '\0') {
                sprintf(newSemanticName, "%s.%s", semanticName, GetAtomString(atable, lSymb->name));
            } else {
                newSemanticName[0] = '\0';
            }
            lPrintUniformVariableDescription(out, newSymbolName, lSymb->type, fBind,
                    bindOffset + (lSymb->details.var.addr >> 2), newSemanticName, paramNo);
            lSymb = lSymb->next;
        }
        break;
    default:
        fprintf(out, "%s *** unknown category 0x%08x ***\n", Cg->theHAL->comment, category);
        break;
    }
} // lPrintUniformVariableDescription

static void lPrintVaryingVariableDescription(FILE *out, const char *symbolName,
                                             Symbol *fSymb, const char *scopeName, int paramNo)
{
    char str1[100], str2[100], newSymbolName[1024];
    int category, len, len2, mname, semantics;
    const char *bindingRegName;
    Binding *lBind;
    Symbol *lSymb;
    Type *lType;

    lType = fSymb->type;
    if (GetCategory(lType) == TYPE_CATEGORY_FUNCTION) {
        lType = lType->fun.rettype;
        semantics = 0;
        lBind = NULL;
    } else {
        semantics = fSymb->details.var.semantics;
        lBind = fSymb->details.var.bind;
    }
    category = GetCategory(lType);
    switch (category) {
    case TYPE_CATEGORY_SCALAR:
    case TYPE_CATEGORY_ARRAY:
        if (IsScalar(lType) && Cg->theHAL->IsTexobjBase(GetBase(lType)))
            return;                     // a uniform: its struct's leaves
        if (IsScalar(lType) || IsVector(lType, &len)) {
            FormatTypeStringRT(str1, sizeof(str1), str2, sizeof(str1), VaryingType(lType), 1);
            if (lBind) {
                if (lBind->none.properties & BIND_HIDDEN)
                    return;
                mname = semantics ? semantics : lBind->conn.rname;
                switch (lBind->none.kind) {
                case BK_CONNECTOR:
                    bindingRegName = GetAtomString(atable, lBind->conn.rname);
                    break;
                default:
                    bindingRegName = "?????";
                    break;
                }
            } else {
                // No binding
                bindingRegName = "";
            }
            fprintf(out, "%svar %s %s%s", Cg->theHAL->comment, str1, symbolName, str2);
            fprintf(out, " : %s.%s", scopeName, GetAtomString(atable, mname));
            fprintf(out, " : %s", bindingRegName);
            fprintf(out, " : %d", paramNo);
            fprintf(out, " : %d", 1);
            fprintf(out, "\n");
        } else if (lBind && semantics && IsVaryingRows(lType)) {
            // A varying array or matrix: each element or row is a connector member of its own (see
            // BuildSemanticStructs), so each gets a line.
            Symbol *conn = strcmp(scopeName, "$vout") ? Cg->theHAL->varyingIn : Cg->theHAL->varyingOut;
            Binding *eBind;
            int k, esem;

            FormatTypeStringRT(str1, sizeof(str1), str2, sizeof(str1), VaryingType(lType->arr.eltype), 1);
            for (k = 0; k < lType->arr.numels; k++) {
                esem = ArrayElementSemantic(semantics, k);
                lSymb = LookUpLocalSymbol(conn->type->str.members, esem);
                if (!lSymb || !(eBind = lSymb->details.var.bind) || eBind->none.kind != BK_CONNECTOR)
                    continue;
                fprintf(out, "%svar %s %s[%d]%s : %s.%s : %s : %d : %d\n", Cg->theHAL->comment, str1,
                        symbolName, k, str2, scopeName, GetAtomString(atable, esem),
                        GetAtomString(atable, eBind->conn.rname), paramNo, 1);
            }
        } else {
            // Can't have a varying array!  No way to specify bindings!
            fprintf(out, "%s *** Can't have varying nonpacked array ***\n", Cg->theHAL->comment);
        }
        break;
    case TYPE_CATEGORY_STRUCT:
        lSymb = lType->str.members->symbols;
        while (lSymb) {
            if (GetDomain(lSymb->type) == TYPE_DOMAIN_UNIFORM && !strcmp(scopeName, "$vin")) {
                lSymb = lSymb->next;    // printed with the samplers (the struct's leaves)
                continue;
            }
            if (*symbolName != '\0') {
                sprintf(newSymbolName, "%s.%s", symbolName, GetAtomString(atable, lSymb->name));
            } else {
                strcpy(newSymbolName, GetAtomString(atable, lSymb->name));
            }
            lPrintVaryingVariableDescription(out, newSymbolName, lSymb, scopeName, paramNo);
            lSymb = lSymb->next;
        }
        break;
    default:
        fprintf(out, "%s *** unknown category 0x%08x ***\n", Cg->theHAL->comment, category);
        break;
    }
} // lPrintVaryingVariableDescription

/*
 * lOutputParameterTypes()
 *
 */

static void lOutputParameterTypes(FILE *out, Symbol *program)
{
    Symbol *lSymb;
    SymbolList *lGlobals;
    UniformSemantic *lUniform;
    const char *semanticName, *symbolName, *varyingScopeName;
    int paramNo;
    Type *lType, *retType;

    // 1. Profile:

    fprintf(out, "%sprofile %s\n", Cg->theHAL->comment, GetAtomString(atable, Cg->theHAL->profileName));

    // 2. Program:

    fprintf(out, "%sprogram %s\n", Cg->theHAL->comment, GetAtomString(atable, program->name));

    // 3. Uniform semantic table:

    lUniform = Cg->theHAL->uniforms;
    while (lUniform) {
        fprintf(out, "%ssemantic ", Cg->theHAL->comment);
        if (lUniform->gname)
            fprintf(out, "%s.", GetAtomString(atable, lUniform->gname));
        fprintf(out, "%s", GetAtomString(atable, lUniform->vname));
        if (lUniform->semantic)
            fprintf(out, " : %s", GetAtomString(atable, lUniform->semantic));
        fprintf(out, "\n");
        lUniform = lUniform->next;
    }

    // 4. Global uniform variables:

    lGlobals = Cg->theHAL->uniformGlobal;
    while (lGlobals) {
        lSymb = lGlobals->symb;
        if (lSymb) {
            if (lSymb->details.var.semantics) {
                semanticName = GetAtomString(atable, lSymb->details.var.semantics);
            } else {
                semanticName = "";
            }
            symbolName = GetAtomString(atable, lSymb->name);
            lPrintUniformVariableDescription(out, symbolName, lSymb->type,
                            lSymb->details.var.bind, 0, semanticName, -1);
        }
        lGlobals = lGlobals->next;
    }

    // 5. Parameters:

    paramNo = 0;
    lSymb = program->details.fun.params;
    while (lSymb) {
        symbolName = GetAtomString(atable, lSymb->name);
        if (lSymb->details.var.leaves) {
            SymbolList *lLeaf;  // a uniform struct: its members, each a uniform of its own (of a
                                // varying one, its samplers)

            varyingScopeName = GetQualifiers(lSymb->type) & TYPE_QUALIFIER_OUT ? "$vout" : "$vin";
            if (!(GetDomain(lSymb->type) & TYPE_DOMAIN_UNIFORM) && !(lSymb->properties & SYMB_SPLIT_VARYING))
                lPrintVaryingVariableDescription(out, symbolName, lSymb, varyingScopeName, paramNo);
            for (lLeaf = lSymb->details.var.leaves; lLeaf; lLeaf = lLeaf->next) {
                if (GetDomain(lLeaf->symb->type) != TYPE_DOMAIN_UNIFORM) {
                    // (others are variables of the program's)
                    if ((lSymb->properties & SYMB_SPLIT_VARYING) && lLeaf->symb->details.var.bind)
                        lPrintVaryingVariableDescription(out, GetAtomString(atable, lLeaf->symb->name),
                                                         lLeaf->symb, varyingScopeName, paramNo);
                    continue;
                }
                lPrintUniformVariableDescription(out, GetAtomString(atable, lLeaf->symb->name),
                                lLeaf->symb->type, lLeaf->symb->details.var.bind, 0, "", paramNo);
            }
        } else if (GetDomain(lSymb->type) & TYPE_DOMAIN_UNIFORM) {
            if (lSymb->details.var.semantics) {
                semanticName = GetAtomString(atable, lSymb->details.var.semantics);
            } else {
                semanticName = "";
            }
            lPrintUniformVariableDescription(out, symbolName, lSymb->type,
                            lSymb->details.var.bind, 0, semanticName, paramNo);
        } else {
            if (GetQualifiers(lSymb->type) & TYPE_QUALIFIER_OUT) {
                varyingScopeName = "$vout";
            } else {
                varyingScopeName = "$vin";
            }
            lPrintVaryingVariableDescription(out, symbolName, lSymb, varyingScopeName, paramNo);
        }
        paramNo++;
        lSymb = lSymb->next;
    }

    // 6. Function return value:

    lType = program->type;
    retType = lType->fun.rettype;
    if (GetCategory(retType) == TYPE_CATEGORY_STRUCT) {
        lPrintVaryingVariableDescription(out, "", program, "$vout", -1);
    } else if (program->details.fun.retVar) {
        lPrintVaryingVariableDescription(out, GetAtomString(atable, program->name),
                                         program->details.fun.retVar, "$vout", -1);
    }
} // lOutputParameterTypes

/*
 * lOutputConstantBindings() - Output the constant bindings in the HAL.
 *
 */

static void lOutputConstantBindings(FILE *out, slHAL *fHAL)
{
    BindingList *lBindList;
    Binding *lBind;
    int ii;

    lBindList = fHAL->constantBindings;
    while (lBindList) {
        lBind = lBindList->binding;
        if (lBind->none.kind == BK_CONSTANT) {
            fprintf(out, "%sconst %s[%d] =", fHAL->comment,
                GetAtomString(atable, lBind->constdef.rname), lBind->constdef.regno);
            for (ii = 0; ii < lBind->constdef.size; ii++)
                fprintf(out, " %.7g", lBind->constdef.val[ii]);
            fprintf(out, "\n");
        }
        lBindList = lBindList->next;
    }
} // lOutputConstantBindings

/*
 * lOutputDefaultBindings() - Output the constant bindings in the HAL.
 *
 */

static void lOutputDefaultBindings(FILE *out, slHAL *fHAL)
{
    BindingList *lBindList;
    Binding *lBind;
    int ii;

    lBindList = fHAL->defaultBindings;
    while (lBindList) {
        lBind = lBindList->binding;
        if (lBind->none.kind == BK_DEFAULT) {
            fprintf(out, "%sdefault ", fHAL->comment);
            if (lBind->constdef.gname)
                fprintf(out, " %s.", GetAtomString(atable, lBind->constdef.gname));
            fprintf(out, "%s =", GetAtomString(atable, lBind->constdef.lname));
            if (lBind->constdef.all && lBind->constdef.nall > 1) {
                // every register of an array or matrix, a comma between them
                for (ii = 0; ii < lBind->constdef.nall * 4; ii++)
                    fprintf(out, "%s %.7g", ii && !(ii & 3) ? "," : "", lBind->constdef.all[ii]);
            } else {
                for (ii = 0; ii < lBind->constdef.size; ii++)
                    fprintf(out, " %.7g", lBind->constdef.val[ii]);
            }
            fprintf(out, "\n");
        }
        lBindList = lBindList->next;
    }
} // lOutputDefaultBindings

void OutputBindings(FILE *out, slHAL *fHAL, Symbol *program)
{
    lOutputVendorVersion(out, fHAL);
    lOutputParameterTypes(out, program);
    lOutputConstantBindings(out, fHAL);
    lOutputDefaultBindings(out, fHAL);
} // OutputBindings

///////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////// Main Compile Control ////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * CompileProgram() - The final call from the parser.  If there weren't any errors, perform
 *         optimizations, register allocation, code generation, etc.
 *
 * Returns: Number of errors.
 *
 */

int CompileProgram(CgStruct *Cg, SourceLoc *loc, Scope *fScope)
{
    slHAL *theHAL = Cg->theHAL;
    Symbol *program;
    Scope *lScope;
    stmt *lStmt;
    int lResolved, lUnrolled;

    ReportFunctionErrors(fScope);
    if (GetErrorCount() == 0) {
        if (fScope->programs) {
            theHAL->globalScope = fScope;
            program = fScope->programs->symb;
            BuildSemanticStructs(loc, fScope, program);
            FindGlobalCopies(fScope, program);
            CheckFunctionDefinitions(loc, fScope, program);
            if (GetErrorCount() != 0)
                goto done;

            // Convert to Basic Blocks Format goes here...

            // Inline appropriate function calls...

            lScope = program->details.fun.locals;
            lStmt = program->details.fun.statements;
            lStmt = ConcatStmts(fScope->initStmts, lStmt);
            if (GetErrorCount() == 0) {
                lStmt = ExpandInlineFunctionCalls(lScope, lStmt, NULL);
                // calls through interfaces: the methods of the structs they hold, inlined in turn;
                // through an element of an array at a loop's counter, once the loop is unrolled
                lUnrolled = 0;
                while ((lResolved = ResolveInterfaceCalls(lScope, lStmt, lUnrolled)) != 0) {
                    if (lResolved > 0) {
                        lStmt = ExpandInlineFunctionCalls(lScope, lStmt, NULL);
                    } else if (lResolved == -2 && !lUnrolled) {
                        PostApplyToExpressions(ExpandIncDecExpr, lStmt, NULL, 0);
                        PostApplyToExpressions(ExpandCompoundAssignmentExpr, lStmt, NULL, 0);
                        if (theHAL->GetCapsBit(CAPS_UNROLL_LOOPS))
                            lStmt = UnrollConstantLoops(lStmt, 256, theHAL->GetCapsBit(CAPS_UNROLL_BREAK_LOOPS),
                                                        theHAL->GetCapsBit(CAPS_NO_CONTINUE), NULL);
                        lUnrolled = 1;
                    } else {
                        break;
                    }
                }
                PostApplyToExpressions(CheckForHiddenVaryingReferences, lStmt, NULL, 0);
                if (Cg->options.DumpParseTree || Cg->options.DumpNodeTree) {
                    program->details.fun.statements = lStmt;
                    printf("=======================================================================\n");
                    printf("After inlining functions:\n");
                    printf("=======================================================================\n");
                    PrintSymbolTree(program->details.fun.locals->symbols);
                    if (Cg->options.DumpParseTree)
                        PrintFunction(program);
                    if (Cg->options.DumpNodeTree)
                        BPrintFunction(program);
                    printf("=======================================================================\n");
                }

                CheckJumps(lStmt, 0);
                CheckConnectorUsageMain(program, lStmt);
                lStmt = ConvertDebugCalls(loc, lScope, lStmt, Cg->options.DebugMode);
                PostApplyToExpressions(ExpandIncDecExpr, lStmt, NULL, 0);
                PostApplyToExpressions(ExpandCompoundAssignmentExpr, lStmt, NULL, 0);
                if (Cg->valueAssigns > 0)
                    lStmt = PostApplyToStatements(ExpandAssignmentValuesStmt, lStmt, NULL, 0);
                lStmt = PostApplyToStatements(FlattenCommasStmt, lStmt, NULL, 0);
                lStmt = PostApplyToStatements(RemoveEmptyStatementsStmt, lStmt, NULL, 0);
                lStmt = PostApplyToStatements(FlattenChainedAssignmentsStmt, lStmt, NULL, 0);
                PostApplyToExpressions(ConvertNamedConstantsExpr, lStmt, NULL, 0);
                if (theHAL->GetCapsBit(CAPS_DECONSTRUCT_MATRICES))
                    lStmt = DeconstructMatrices(lScope, lStmt);
                lStmt = FlattenStructAssignments(lScope, lStmt);
                if (theHAL->GetCapsBit(CAPS_UNROLL_LOOPS))
                    lStmt = UnrollConstantLoops(lStmt, 256, theHAL->GetCapsBit(CAPS_UNROLL_BREAK_LOOPS),
                                               theHAL->GetCapsBit(CAPS_NO_CONTINUE), NULL);
                lStmt = RemoveDeadBranches(lStmt);
                PostApplyToExpressions(CheckIndexExpr, lStmt, NULL, 0);
                // the members of uniform structs, and of local structs that hold structs or arrays
                // of them: variables of their own (indices now constant)
                lUnrolled = 0;
                PostApplyToExpressions(StructLeafExpr, lStmt, lScope, 0);
                PostApplyToExpressions(StructLeftExpr, lStmt, &lUnrolled, 0);
                if (GetErrorCount() == 0)
                    CheckUnsetVariables(program, lStmt);
                lBranchNestedIfs = theHAL->GetCapsBit(CAPS_BRANCH_NESTED_IFS);
                lBranchSelects = theHAL->GetCapsBit(CAPS_BRANCH_SELECTS);
                lBranchUniformIfs = theHAL->GetCapsBit(CAPS_BRANCH_UNIFORM_IFS);
                if (!theHAL->GetCapsBit(CAPS_DONT_FLATTEN_IF_STATEMENTS))
                    lStmt = FlattenIfStatements(lScope, lStmt, 1);

                // Optimizations:

                ApplyToTopExpressions(SubstituteConstScalars, lStmt, NULL, 0);
                PostApplyToExpressions(ConstantFoldNode, lStmt, NULL, 0);
                ApplyToTopExpressions(ResolveSelects, lStmt, NULL, 0);

                // Lots more optimization stuff goes here...

                if (Cg->options.DumpFinalTree) {
                    program->details.fun.statements = lStmt;
                    printf("=======================================================================\n");
                    printf("Final program:\n");
                    printf("=======================================================================\n");
                    PrintSymbolTree(program->details.fun.locals->symbols);
                    PrintFunction(program);
                    if (Cg->options.DumpNodeTree)
                        BPrintFunction(program);
                    printf("=======================================================================\n");
                }
            }

            program->details.fun.statements = lStmt;
            if (!theHAL->GetCapsBit(CAPS_LATE_BINDINGS))
                OutputBindings(Cg->options.outfd, theHAL, program);
            if (GetErrorCount() == 0) {
                if (!Cg->options.NoCodeGen)
                    theHAL->GenerateCode(loc, fScope, program);
                if (PixelIfBranches < 0) {
                    // it took too many registers or instructions with its per-pixel branch
                    lStmt = FlattenIfStatements(lScope, lFlatStatements, 0);
                    ApplyToTopExpressions(SubstituteConstScalars, lStmt, NULL, 0);
                    PostApplyToExpressions(ConstantFoldNode, lStmt, NULL, 0);
                    ApplyToTopExpressions(ResolveSelects, lStmt, NULL, 0);
                    program->details.fun.statements = lStmt;
                    theHAL->GenerateCode(loc, fScope, program);
                }
            }

            if (Cg->options.ErrorMode)
                CheckAllErrorsGenerated();

        } else {
            SemanticError(loc, ERROR___NO_PROGRAM);
        }
    }
done:
    return GetErrorCount();
} // CompileProgram

///////////////////////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////// End of compile.c //////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////
