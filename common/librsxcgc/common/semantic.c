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
// semantic.c
//

#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "slglobals.h"

/*
 * lFlattenConst() - The scalars of an initializer in order ({ {1, 2}, 3 }, float3(1, 2, 3) and
 * float3x3(1, 2, ...) alike), at most max of them. Returns how many, -1 if a part is not constant. Each element is
 * folded on its own: FoldConstants of a list of lists keeps only the first list's first elements.
 */

static int lFlattenConst(expr *fExpr, float *fVal, int n, int max)
{
    constant *pconst;
    int ii, count;

    if (!fExpr)
        return n;
    if (fExpr->common.kind != CONST_N && !(fExpr->common.kind == BINARY_N && fExpr->bin.op == EXPR_LIST_OP) &&
        !(fExpr->common.kind == UNARY_N && fExpr->un.op == VECTOR_V_OP))
        fExpr = FoldConstants(fExpr);
    switch (fExpr->common.kind) {
    case CONST_N:
        pconst = (constant *) fExpr;
        switch (pconst->op) {
        case FCONST_V_OP: case HCONST_V_OP: case XCONST_V_OP:
        case ICONST_V_OP: case BCONST_V_OP:
            count = SUBOP_GET_S1(pconst->subop);
            break;
        case FCONST_OP: case HCONST_OP: case XCONST_OP:
        case ICONST_OP: case BCONST_OP:
            count = 1;
            break;
        default:
            return -1;
        }
        for (ii = 0; ii < count; ii++) {
            if (n >= max)
                return -1;
            switch (pconst->op) {
            case ICONST_V_OP: case BCONST_V_OP: case ICONST_OP: case BCONST_OP:
                fVal[n++] = (float) pconst->val[ii].i;
                break;
            default:
                fVal[n++] = pconst->val[ii].f;
                break;
            }
        }
        return n;
    case BINARY_N:
        // a matrix constructor: a call with its rows (lMatrixConstructor)
        if (fExpr->bin.op == FUN_CALL_OP && fExpr->bin.left->common.kind == SYMB_N &&
            !strncmp(GetAtomString(atable, fExpr->bin.left->sym.symbol->name), "__mrows", 7)) {
            for (fExpr = fExpr->bin.right; fExpr && n >= 0; fExpr = fExpr->bin.right)
                n = lFlattenConst(fExpr->bin.left, fVal, n, max);
            return n;
        }
        if (fExpr->bin.op != EXPR_LIST_OP)
            return -1;
        n = lFlattenConst(fExpr->bin.left, fVal, n, max);
        return n < 0 ? n : lFlattenConst(fExpr->bin.right, fVal, n, max);
    case UNARY_N:
        if (fExpr->un.op != VECTOR_V_OP)
            return -1;
        return lFlattenConst(fExpr->un.arg, fVal, n, max);
    default:
        return -1;
    }
} // lFlattenConst

/*
 * lLayOutConst() - Places the scalars flat[*fPos..] by fType's registers into fOut (4 floats a
 * register, from register *fReg on): a scalar or vector takes one, a matrix one a row, an array its
 * elements in turn. Returns 0 if the type is one it does not lay out.
 */

static int lLayOutConst(Type *fType, const float *flat, int nflat, int *fPos, float *fOut, int *fReg,
                        int maxRegs)
{
    int ii, jj, len, len2;

    if (GetCategory(fType) == TYPE_CATEGORY_SCALAR) {
        len = len2 = 1;
    } else if (IsMatrix(fType, &len, &len2)) {
        ;
    } else if (IsVector(fType, &len)) {
        len2 = 1;
    } else if (GetCategory(fType) == TYPE_CATEGORY_ARRAY) {
        for (ii = 0; ii < fType->arr.numels; ii++) {
            if (!lLayOutConst(fType->arr.eltype, flat, nflat, fPos, fOut, fReg, maxRegs))
                return 0;
        }
        return 1;
    } else {
        return 0;
    }
    for (jj = 0; jj < len2; jj++, (*fReg)++) {
        if (*fReg >= maxRegs)
            return 0;
        for (ii = 0; ii < 4; ii++)
            fOut[*fReg * 4 + ii] = ii < len && *fPos < nflat ? flat[(*fPos)++] : 0.0f;
    }
    return 1;
} // lLayOutConst

/*
 * lAddDefault() - Records the default value of uniform fSymb from its initializer: every register
 * of it, an array's elements and a matrix's rows included.
 */

#define MAX_DEFAULT_REGS 256

static void lAddDefault(Symbol *fSymb)
{
    float flat[MAX_DEFAULT_REGS * 4], regval[MAX_DEFAULT_REGS * 4], *all;
    int nflat, pos = 0, regs = 0;
    Binding *lBind;

    nflat = lFlattenConst(fSymb->details.var.init, flat, 0, MAX_DEFAULT_REGS * 4);
    if (nflat < 0 || !lLayOutConst(fSymb->type, flat, nflat, &pos, regval, &regs, MAX_DEFAULT_REGS) || !regs) {
        SemanticWarning(&fSymb->loc, 9999, "default value of \"%s\" not recorded: not a constant, or too large",
                        GetAtomString(atable, fSymb->name));
        return;
    }
    all = (float *) malloc(regs * 4 * sizeof(float));
    memcpy(all, regval, regs * 4 * sizeof(float));
    lBind = NewConstDefaultBinding(0, fSymb->name, 4, 0, 0, all);
    lBind->constdef.kind = BK_DEFAULT;
    lBind->constdef.all = all;
    lBind->constdef.nall = regs;
    AddDefaultBinding(lBind);
} // lAddDefault

/*
 * lNewUniformSemantic() - Add an entry to the uniform semantic table.
 *
 */
static void lNewUniformSemantic(int gname, Symbol *fSymb, int semantics)
{
    UniformSemantic *lUniform, *nUniform;

    lUniform = NewUniformSemantic(gname, fSymb->name, semantics);
    nUniform = Cg->theHAL->uniforms;
    if (nUniform) {
        while (nUniform->next)
            nUniform = nUniform->next;
        nUniform->next = lUniform;
    } else {
        Cg->theHAL->uniforms = lUniform;
    }
} // lNewUniformSemantic

static int lBindUniformVariable(Symbol *fSymb, int gname, int IsParameter);

/*
 * Uniform structs. A uniform of a struct type (or an array of structs) is bound as its members,
 * each a uniform of its own, named as the reference compiler names them: "u.c", "u.in.a",
 * "arr[1].c". So is a uniform array of samplers, "t[0]", "t[1]", each with a unit. The struct's symbol keeps their list (details.var.leaves); the program's paths to
 * them become their symbols once loops are unrolled (StructLeafExpr). So do a program's local
 * structs that hold a struct, and its local arrays of structs (lSplitLocal): each member a
 * local variable of its own, made when a path first names it (the code generator keeps one
 * level of members of a local struct, and arrays of scalars, vectors and matrices).
 * A uniform array of structs at an index not known at compile time ("ls[i].c", a vertex
 * program's dynamic loop): its members are bound one element after the other, so the member is
 * read through an array over all of them whose elements are as many float4 as a struct takes,
 * "view[i][offset]" (as the reference compiler lays them out and reads them); a matrix member
 * as "(float3x3) view[i][offset]", its rows from there on.
 */

// a sampler, or an array of them
static int lIsSampler(Type *fType)
{
    while (IsCategory(fType, TYPE_CATEGORY_ARRAY))
        fType = fType->arr.eltype;
    return IsScalar(fType) && Cg->theHAL->IsTexobjBase(GetBase(fType));
} // lIsSampler

int IsUniformStructType(Type *fType)
{
    if (IsCategory(fType, TYPE_CATEGORY_ARRAY) && lIsSampler(fType))
        return 1;
    while (IsCategory(fType, TYPE_CATEGORY_ARRAY))
        fType = fType->arr.eltype;
    return IsCategory(fType, TYPE_CATEGORY_STRUCT);
} // IsUniformStructType

// ("semantics": a sampler's texture unit, an array's first one)

static void lAddUniformLeaves(Symbol *fRoot, const char *prefix, Type *fType, int semantics,
                              int gname, int IsParameter, SymbolList ***fTail)
{
    char name[512];
    Symbol *lSymb;
    Type *lType;
    SymbolList *lList;
    int ii, count;

    if (IsCategory(fType, TYPE_CATEGORY_STRUCT)) {
        if (!fType->str.members)
            return;
        for (lSymb = fType->str.members->symbols; lSymb; lSymb = lSymb->next) {
            snprintf(name, sizeof(name), "%s.%s", prefix, GetAtomString(atable, lSymb->name));
            lAddUniformLeaves(fRoot, name, lSymb->type,
                              lIsSampler(lSymb->type) ? lSymb->details.var.semantics : 0, gname,
                              IsParameter, fTail);
        }
    } else if (IsCategory(fType, TYPE_CATEGORY_ARRAY) && IsUniformStructType(fType)) {
        count = 1;
        for (lType = fType->arr.eltype; IsCategory(lType, TYPE_CATEGORY_ARRAY); lType = lType->arr.eltype)
            count *= lType->arr.numels;
        for (ii = 0; ii < fType->arr.numels; ii++) {
            snprintf(name, sizeof(name), "%s[%d]", prefix, ii);
            lAddUniformLeaves(fRoot, name, fType->arr.eltype,
                              semantics && lIsSampler(fType) ? ArrayElementSemantic(semantics, ii * count) : 0,
                              gname, IsParameter, fTail);
        }
    } else {
        lType = DupType(fType);
        lType->properties = (lType->properties & ~TYPE_DOMAIN_MASK) | TYPE_DOMAIN_UNIFORM;
        lSymb = NewSymbol(&fRoot->loc, GlobalScope, LookUpAddString(atable, prefix), lType, VARIABLE_S);
        lSymb->properties = fRoot->properties & SYMB_IS_PARAMETER;
        lSymb->details.var.semantics = semantics;
        if (lBindUniformVariable(lSymb, gname, IsParameter)) {
            lList = (SymbolList *) malloc(sizeof(SymbolList));
            lList->next = NULL;
            lList->symb = lSymb;
            **fTail = lList;
            *fTail = &lList->next;
        }
    }
} // lAddUniformLeaves

/*
 * lUniformLeafPath() - The name of the member a path into a uniform struct names ("u.in.a"),
 *         and the struct's symbol; 0 if it is no such path.
 */

/*
 * lSplitLocal() - Is this a local variable of the program (fLocals) to split into its members?
 */

static int lSplitLocal(Symbol *fSymb, Scope *fLocals)
{
    Type *lType = fSymb->type;
    Symbol *lMember;

    if (!fLocals || (fSymb->properties & SYMB_IS_PARAMETER) ||
        LookUpLocalSymbol(fLocals, fSymb->name) != fSymb || !IsUniformStructType(lType))
        return 0;
    if (IsCategory(lType, TYPE_CATEGORY_ARRAY))
        return 1;                       // an array of structs
    if (!lType->str.members)
        return 0;
    for (lMember = lType->str.members->symbols; lMember; lMember = lMember->next) {
        if (IsUniformStructType(lMember->type))
            return 1;                   // a struct holding one
    }
    return 0;
} // lSplitLocal

static int lUniformLeafPath(expr *fExpr, char *name, int size, Symbol **fRoot, Scope *fLocals,
                            expr **fDynamic)
{
    int len, index;

    switch (fExpr->common.kind) {
    case SYMB_N:
        if (fExpr->sym.op != VARIABLE_OP || fExpr->sym.symbol->kind != VARIABLE_S ||
            (!fExpr->sym.symbol->details.var.leaves && !lSplitLocal(fExpr->sym.symbol, fLocals)))
            return 0;
        *fRoot = fExpr->sym.symbol;
        snprintf(name, size, "%s", GetAtomString(atable, fExpr->sym.symbol->name));
        return 1;
    case BINARY_N:
        if (fExpr->bin.op == MEMBER_SELECTOR_OP) {
            if (!lUniformLeafPath(fExpr->bin.left, name, size, fRoot, fLocals, fDynamic))
                return 0;
            len = strlen(name);
            snprintf(name + len, size - len, ".%s",
                     GetAtomString(atable, fExpr->bin.right->sym.symbol->name));
            return 1;
        }
        if (fExpr->bin.op == ARRAY_INDEX_OP) {
            if (!lUniformLeafPath(fExpr->bin.left, name, size, fRoot, fLocals, fDynamic))
                return 0;
            if (!GetConstantInt(fExpr->bin.right, &index)) {
                // an index not known at compile time: the uniform array of structs itself only
                if (!fDynamic || *fDynamic || fExpr->bin.left->common.kind != SYMB_N ||
                    GetDomain((*fRoot)->type) != TYPE_DOMAIN_UNIFORM)
                    return 0;
                *fDynamic = fExpr->bin.right;
                index = 0;
            }
            len = strlen(name);
            snprintf(name + len, size - len, "[%d]", index);
            return 1;
        }
        return 0;
    default:
        return 0;
    }
} // lUniformLeafPath

typedef struct StructView_Rec {
    struct StructView_Rec *next;
    Symbol *root, *view;
    int stride;
} StructView;

static StructView *lViews;

/*
 * ResetSemanticState() - Forget the struct views (in the pools of a compilation that ended).
 */

void ResetSemanticState(void)
{
    lViews = NULL;
} // ResetSemanticState

/*
 * lStructView() - The array of float4 over the members of a uniform array of structs, bound one
 *         element after the other; NULL if they are not.
 */

static StructView *lStructView(Symbol *fRoot)
{
    StructView *lView;
    SymbolList *lList;
    Binding *lBind, *b;
    Type *lType, *lElement;
    int next, total;

    for (lView = lViews; lView; lView = lView->next) {
        if (lView->root == fRoot)
            return lView;
    }
    if (!fRoot->details.var.leaves || !(b = fRoot->details.var.leaves->symb->details.var.bind) ||
        b->none.kind != BK_REGARRAY)
        return NULL;
    next = b->reg.regno;
    for (lList = fRoot->details.var.leaves; lList; lList = lList->next) {
        lBind = lList->symb->details.var.bind;
        if (!lBind || lBind->none.kind != BK_REGARRAY || lBind->reg.regno != next)
            return NULL;
        next += lBind->reg.count;
    }
    total = next - b->reg.regno;
    lElement = NewType(TYPE_CATEGORY_ARRAY | TYPE_BASE_FLOAT, 0);
    lElement->arr.eltype = GetStandardType(TYPE_BASE_FLOAT, 4, 0);
    lElement->arr.numels = total / fRoot->type->arr.numels;
    lElement->arr.size = Cg->theHAL->GetSizeof(lElement);
    lType = NewType(TYPE_CATEGORY_ARRAY | TYPE_DOMAIN_UNIFORM | TYPE_BASE_FLOAT, 0);
    lType->arr.eltype = lElement;
    lType->arr.numels = fRoot->type->arr.numels;
    lType->arr.size = Cg->theHAL->GetSizeof(lType);
    lView = (StructView *) malloc(sizeof(StructView));
    lView->root = fRoot;
    lView->view = NewSymbol(&fRoot->loc, GlobalScope, fRoot->name, lType, VARIABLE_S);
    lBind = (Binding *) malloc(sizeof(Binding));
    *lBind = *b;
    lBind->reg.count = total;
    lBind->reg.size = 4;
    lView->view->details.var.bind = lBind;
    lView->stride = total / fRoot->type->arr.numels;
    lView->next = lViews;
    lViews = lView;
    return lView;
} // lStructView

/*
 * lDynamicLeaf() - The member of a uniform array of structs at an index not known at compile
 *         time: "view[i][offset]", the leaf of element 0 at offset; NULL if not.
 */

static expr *lDynamicLeaf(Symbol *fRoot, Symbol *fLeaf, expr *fIndex)
{
    StructView *lView = lStructView(fRoot);
    Binding *b = fLeaf->details.var.bind;
    expr *lExpr;
    int len, mask, ii;

    if (!lView || !b)
        return NULL;
    if (IsScalar(fLeaf->type)) {
        len = 0;
    } else if (IsMatrix(fLeaf->type, &len, &mask)) {
        len = -1;
    } else if (!IsVector(fLeaf->type, &len)) {
        return NULL;
    }
    lExpr = NewIndexOperator(Cg->pLastSourceLoc, GenSymb(lView->view), DupExpr(fIndex));
    lExpr = NewIndexOperator(Cg->pLastSourceLoc, lExpr,
                             GenIntConst(b->reg.regno - lView->view->details.var.bind->reg.regno));
    if (len < 0) {
        // a matrix: its rows from that float4 on, "(float3x3) view[i][offset]" (the code
        // generator reads a matrix conversion from the registers of its operand)
        lExpr = (expr *) NewUnopSubNode(CAST_CM_OP, SUBOP_CM(4, TYPE_BASE_FLOAT, 4, TYPE_BASE_FLOAT), lExpr);
        lExpr->un.type = fLeaf->type;
        return lExpr;
    }
    if (len < 4) {
        for (ii = mask = 0; ii < len; ii++)
            mask |= ii << (ii * 2);
        lExpr = (expr *) NewUnopSubNode(SWIZZLE_Z_OP, SUBOP_Z(mask, len, 4, TYPE_BASE_FLOAT), lExpr);
        lExpr->un.type = fLeaf->type;
    }
    return lExpr;
} // lDynamicLeaf

/*
 * StructLeafExpr() - A path to a member of a uniform struct (or of a local one split, the
 *         program's locals in arg1): the member's own variable.
 */

expr *StructLeafExpr(expr *fExpr, void *arg1, int arg2)
{
    Scope *lLocals = (Scope *) arg1;
    char name[512];
    Symbol *lRoot, *lSymb;
    SymbolList *lList;
    expr *lDynamic = NULL, *lExpr;
    int atom;

    if (fExpr->common.kind != BINARY_N ||
        (fExpr->bin.op != MEMBER_SELECTOR_OP && fExpr->bin.op != ARRAY_INDEX_OP) ||
        IsUniformStructType(fExpr->common.type) ||
        !lUniformLeafPath(fExpr, name, sizeof(name), &lRoot, lLocals, &lDynamic))
        return fExpr;
    atom = LookUpAddString(atable, name);
    for (lList = lRoot->details.var.leaves; lList; lList = lList->next) {
        if (lList->symb->name == atom) {
            if (!lDynamic)
                return (expr *) NewSymbNode(VARIABLE_OP, lList->symb);
            lExpr = lDynamicLeaf(lRoot, lList->symb, lDynamic);
            return lExpr ? lExpr : fExpr;
        }
    }
    if (lDynamic)
        return fExpr;
    if (GetDomain(lRoot->type) == TYPE_DOMAIN_UNIFORM)
        return fExpr;
    // a local struct's member, the first time: a local variable of its own
    lSymb = DefineVar(&lRoot->loc, lLocals, atom, fExpr->common.type);
    lList = (SymbolList *) malloc(sizeof(SymbolList));
    lList->symb = lSymb;
    lList->next = lRoot->details.var.leaves;
    lRoot->details.var.leaves = lList;
    return (expr *) NewSymbNode(VARIABLE_OP, lSymb);
} // StructLeafExpr

/*
 * StructLeftExpr() - What is left of a struct after StructLeafExpr: at an index not known at
 *         compile time (or used as a whole).
 */

expr *StructLeftExpr(expr *fExpr, void *arg1, int arg2)
{
    int *count = (int *) arg1;

    if (fExpr->common.kind == SYMB_N && fExpr->sym.op == VARIABLE_OP &&
        fExpr->sym.symbol->kind == VARIABLE_S && fExpr->sym.symbol->details.var.leaves)
    {
        if (!(*count)++)
            SemanticError(Cg->pLastSourceLoc, ERROR___UNIFORM_STRUCT_INDEX);
    }
    return fExpr;
} // UniformStructLeftExpr

/*
 * lPragmaSemantic() - "#pragma bind main.k = C3", "= C 3", "= TEXUNIT3", "= texunit 3": as if the
 *         uniform had that register for its semantic. Returns 0 for any other binding.
 */

static int lPragmaSemantic(Symbol *fSymb, const Binding *fBind)
{
    char name[160], root[128];
    const char *str;
    int index;

    if (fBind->none.kind == BK_TEXUNIT) {
        sprintf(name, "TEXUNIT%d", fBind->texunit.unitno);
    } else if (fBind->none.kind == BK_REGARRAY) {
        snprintf(name, sizeof(name), "%.120s%d", GetAtomString(atable, fBind->reg.rname), fBind->reg.regno);
    } else if (fBind->none.kind == BK_CONNECTOR) {
        snprintf(name, sizeof(name), "%.150s", GetAtomString(atable, fBind->conn.rname));
    } else {
        return 0;
    }
    str = GetAtomString(atable, SemanticName(&fSymb->loc, LookUpAddString(atable, name)));
    if (!HasNumericSuffix(str, root, sizeof(root), &index))
        return 0;
    if (!strcmp(root, "TEX"))       // no unit's name
        return 1;
    if (strcmp(root, "C") && strcmp(root, "TEXUNIT"))
        return 0;
    if (!fSymb->details.var.semantics)
        fSymb->details.var.semantics = LookUpAddString(atable, str);
    return 1;
} // lPragmaSemantic

/*
 * lBindUniformVariable() - Bind a uniform variable to $uniform connector.  Record semantics
 *         value if present.
 */

static int lBindUniformVariable(Symbol *fSymb, int gname, int IsParameter)
{
    int category, domain, qualifiers, OK;
    BindingTree *ltree;
    Binding *lBind;
    SymbolList **lList, *mList, *nList;

    OK = 0;
    category = GetCategory(fSymb->type);
    domain = GetDomain(fSymb->type);
    qualifiers = GetQualifiers(fSymb->type);
    switch (category) {
    case TYPE_CATEGORY_SCALAR:
    case TYPE_CATEGORY_ARRAY:
    case TYPE_CATEGORY_STRUCT:
        if (IsUniformStructType(fSymb->type)) {
            // its members instead, each a uniform of its own
            SymbolList **lTail = &fSymb->details.var.leaves;
            char name[512];     // (the members' names, added, may move the table of names)

            if (lIsSampler(fSymb->type) && (ltree = LookupBinding(gname, fSymb->name)) != NULL)
                lPragmaSemantic(fSymb, &ltree->binding);
            snprintf(name, sizeof(name), "%s", GetAtomString(atable, fSymb->name));
            lAddUniformLeaves(fSymb, name, fSymb->type,
                              lIsSampler(fSymb->type) ? fSymb->details.var.semantics : 0, gname,
                              IsParameter, &lTail);
            return 0;
        }
        ltree = LookupBinding(gname, fSymb->name);
        if (ltree && lPragmaSemantic(fSymb, &ltree->binding))
            ltree = NULL;
        lNewUniformSemantic(gname, fSymb, fSymb->details.var.semantics);
        if (IsParameter) {
            lList = &Cg->theHAL->uniformParam;
        } else {
            lList = &Cg->theHAL->uniformGlobal;
        }
        lBind = /* theHAL-> */ NewBinding(gname, fSymb->name);
        lBind->none.properties = BIND_INPUT | BIND_UNIFORM;
        if (ltree) {
            if (Cg->theHAL->BindUniformPragma(&fSymb->loc, fSymb, lBind, &ltree->binding)) {
                if (!(lBind->none.properties & BIND_UNIFORM)) {
                    SemanticError(&fSymb->loc, ERROR_S_NON_UNIF_BIND_TO_UNIF_VAR,
                                  GetAtomString(atable, fSymb->name));
                    lList = NULL;
                }
            } else {
                SemanticError(&fSymb->loc, ERROR_S_INCOMPATIBLE_BIND_DIRECTIVE,
                              GetAtomString(atable, fSymb->name));
                lList = NULL;
            }
        }
        if (lList && !(lBind->none.properties & BIND_HIDDEN)) {
            OK = 1;
            fSymb->details.var.bind = lBind;
            nList = (SymbolList*) malloc(sizeof(SymbolList));
            nList->next = NULL;
            nList->symb = fSymb;
            if (*lList) {
                mList = *lList;
                while (mList->next != NULL)
                    mList = mList->next;
                mList->next = nList;
            } else {
                *lList = nList;
            }
        }
        break;
    default:
        SemanticError(&fSymb->loc, ERROR_S_ILLEGAL_TYPE_UNIFORM_VAR,
                      GetAtomString(atable, fSymb->name));
        break;
    }
    return OK;
} // lBindUniformVariable

/*
 * IsVaryingArray() - Is this the type of a varying array: an array of scalars or vectors, one
 *         register per element?
 */

int IsVaryingArray(Type *fType)
{
    int len, len2;

    return IsArray(fType) && !IsVector(fType, &len) && !IsMatrix(fType, &len, &len2);
} // IsVaryingArray

/*
 * IsVaryingRows() - Does a varying of this type take one register per element: such an array, or
 *         a matrix, one per row?
 */

int IsVaryingRows(Type *fType)
{
    int len;

    return IsArray(fType) && !IsVector(fType, &len);
} // IsVaryingRows

/*
 * VaryingType() - The type a varying has in its register, and for the application: an int or a
 *         bool is a float there, as with the reference compiler (read, a number other than 0 is
 *         true, and an int is what the application gave, a fraction not dropped).
 */

Type *VaryingType(Type *fType)
{
    Type *lType;
    int len = 0, len2 = 0, base = GetBase(fType);

    if (base != TYPE_BASE_INT && base != TYPE_BASE_BOOLEAN)
        return fType;
    if (IsVaryingArray(fType)) {
        lType = DupType(fType);
        lType->arr.eltype = VaryingType(fType->arr.eltype);
        lType->properties = (lType->properties & ~TYPE_BASE_MASK) | TYPE_BASE_FLOAT;
        return lType;
    }
    if (!IsScalar(fType) && !IsVector(fType, &len) && !IsMatrix(fType, &len, &len2))
        return fType;
    return GetStandardType(TYPE_BASE_FLOAT, len, len2);
} // VaryingType

/*
 * lIsDepth() - Is this a vector the program gives for its depth, "out float4 d : DEPTH"?
 */

static int lIsDepth(Type *fType, int semantics)
{
    const char *str = semantics ? GetAtomString(atable, semantics) : "";
    int len;

    return (!strcmp(str, "DEPTH") || !strcmp(str, "DEPR")) && IsVector(fType, &len) && len > 1;
} // lIsDepth

/*
 * DepthValue() - The value fExpr of a varying for an output of type fType: of a vector for the
 *         depth, z (NULL: it has none, and nothing is written), else fExpr.
 */

expr *DepthValue(SourceLoc *loc, expr *fExpr, Type *fType)
{
    int len;

    if (!IsScalar(fType) || !IsVector(fExpr->common.type, &len) || len < 2)
        return fExpr;
    return len < 3 ? NULL : NewIndexOperator(loc, fExpr, (expr *) NewIConstNode(ICONST_OP, 2, TYPE_BASE_INT));
} // DepthValue

/*
 * lConvertVarying() - A varying's value as its register's type, or back.
 */

static expr *lConvertVarying(expr *fExpr, Type *fType)
{
    int len = 0;

    if (GetBase(fType) == TYPE_BASE_INT && GetBase(fExpr->common.type) == TYPE_BASE_FLOAT) {
        IsVector(fExpr->common.type, &len);
        fExpr->common.type = GetStandardType(TYPE_BASE_INT, len, 0);
    } else if (GetBase(fExpr->common.type) != GetBase(fType) && (IsScalar(fType) || IsVector(fType, &len)))
        ConvertType(fExpr, GetStandardType(GetBase(fType), len, 0), fExpr->common.type, &fExpr, 0, 1);
    return fExpr;
} // lConvertVarying

/*
 * ArrayElementSemantic() - The semantics of element k of a varying array bound to "semantics":
 *         the elements take consecutive registers, so TEXCOORD3 gives TEXCOORD5 for k = 2.
 */

int ArrayElementSemantic(int semantics, int k)
{
    char root[128], name[160];
    int index;

    if (!HasNumericSuffix(GetAtomString(atable, semantics), root, sizeof(root), &index))
        index = 0;
    sprintf(name, "%s%d", root, index + k);
    return LookUpAddString(atable, name);
} // ArrayElementSemantic

/*
 * lAddConnectorMember() - Add a member to a connector struct ($vin or $vout) unless one with this
 *         name is there already.  Returns the member.
 */

static Symbol *lAddConnectorMember(SourceLoc *loc, Scope *fScope, int name, Type *fType, Binding *fBind)
{
    Symbol *lSymb, *mSymb;

    lSymb = LookUpLocalSymbol(fScope, name);
    if (!lSymb) {
        lSymb = AddSymbol(loc, fScope, name, fType, VARIABLE_S);
        lSymb->details.var.bind = fBind;
        if (fScope->symbols != lSymb) {
            mSymb = fScope->symbols;
            while (mSymb->next)
                mSymb = mSymb->next;
            mSymb->next = lSymb;
        }
    }
    return lSymb;
} // lAddConnectorMember

/*
 * lAppendArrayCopies() - Copy a varying array (a matrix: its rows) element by element between the variable "var"
 *         and its connector members, one per element (see lBindVaryingVariable).
 */

static void lAppendArrayCopies(SourceLoc *loc, expr *var, Symbol *fSymb, Binding *fBind,
                               StmtList *instmts, StmtList *outstmts)
{
    Symbol *conn, *mSymb;
    expr *elExpr, *cExpr;
    int k, IsInput;

    IsInput = (fBind->none.properties & BIND_INPUT) != 0;
    conn = IsInput ? Cg->theHAL->varyingIn : Cg->theHAL->varyingOut;
    for (k = 0; k < fSymb->type->arr.numels; k++) {
        mSymb = LookUpLocalSymbol(conn->type->str.members,
                                  ArrayElementSemantic(fSymb->details.var.semantics, k));
        if (!mSymb)
            continue;
        elExpr = NewIndexOperator(loc, DupExpr(var), (expr *) NewIConstNode(ICONST_OP, k, TYPE_BASE_INT));
        cExpr = GenMemberReference((expr *) NewSymbNode(VARIABLE_OP, conn), mSymb);
        if (IsInput)
            AppendStatements(instmts, NewSimpleAssignmentStmt(loc, elExpr,
                                          lConvertVarying(cExpr, elExpr->common.type), 0));
        else
            AppendStatements(outstmts, NewSimpleAssignmentStmt(loc, cExpr,
                                           lConvertVarying(elExpr, cExpr->common.type), 0));
    }
} // lAppendArrayCopies

/*
 * lAssignDefaultSemantics() - Give the varyings of the program declared without a semantic (and
 *         without a #pragma bind) one, as the reference compiler does: once every explicit
 *         semantic is known, each in declaration order takes the profile's lowest free register
 *         of its kind (DefaultVaryingSemantic: "out float4 a, out float4 c : COLOR0" makes a
 *         COLOR1). They are then bound like the others; SYMB_DEFAULT_SEMANTIC keeps the semantic
 *         out of the program's parameter list.
 */

#define MAX_DEFAULT_VARYINGS 64

/*
 * lNoteNamed() - Mark the variables and struct members the function and those it calls name.
 */

#define VARYING_NAMED 0x7a12

static void lNoteNamed(Symbol *fFun);

static expr *lNoteName(expr *fExpr, void *arg1, int arg2)
{
    Symbol *lSymb;
    SymbolList *leaf;
    const char *str;

    // "b.c" of a parameter split (lSplitVaryings): that leaf. (The struct as a whole comes here
    // first as the path's left end: details.var.addr counts those that are not.)
    if (fExpr->common.kind == SYMB_N && fExpr->sym.op == VARIABLE_OP &&
        (fExpr->sym.symbol->properties & SYMB_SPLIT_VARYING)) {
        fExpr->sym.symbol->details.var.addr++;
    } else if (fExpr->common.kind == BINARY_N && fExpr->bin.op == MEMBER_SELECTOR_OP &&
               fExpr->bin.left->common.kind == SYMB_N && fExpr->bin.left->sym.op == VARIABLE_OP &&
               (fExpr->bin.left->sym.symbol->properties & SYMB_SPLIT_VARYING)) {
        fExpr->bin.left->sym.symbol->details.var.addr--;
        for (leaf = fExpr->bin.left->sym.symbol->details.var.leaves; leaf; leaf = leaf->next) {
            str = strrchr(GetAtomString(atable, leaf->symb->name), '.');
            if (str && !strcmp(str + 1, GetAtomString(atable, fExpr->bin.right->sym.symbol->name)))
                leaf->symb->flags = VARYING_NAMED;
        }
    }
    if (fExpr->common.kind == SYMB_N && (lSymb = fExpr->sym.symbol) != NULL &&
        lSymb->flags != VARYING_NAMED) {
        lSymb->flags = VARYING_NAMED;
        if (IsFunction(lSymb))
            lNoteNamed(lSymb);
    }
    return fExpr;
} // lNoteName

static void lNoteNamed(Symbol *fFun)
{
    PostApplyToExpressions(lNoteName, fFun->details.fun.statements, NULL, 0);
} // lNoteNamed

static void lAssignDefaultSemantics(Symbol *program)
{
    Symbol *items[MAX_DEFAULT_VARYINGS], *formal, *member, retSymb, lItem;
    int out[MAX_DEFAULT_VARYINGS], gnames[MAX_DEFAULT_VARYINGS], n = 0, nbound = 0, i, IsOut, sem;
    Symbol *bound[MAX_DEFAULT_VARYINGS];
    int boundOut[MAX_DEFAULT_VARYINGS];
    int skipUnread = 0, k;
    SymbolList *leaf;
    Type *rettype;

    // the varyings: parameters, members of struct parameters, members of a struct returned
    for (formal = program->details.fun.params; formal; formal = formal->next) {
        if (GetDomain(formal->type) == TYPE_DOMAIN_UNIFORM)
            continue;
        IsOut = (GetQualifiers(formal->type) & TYPE_QUALIFIER_OUT) != 0;
        switch (GetCategory(formal->type)) {
        case TYPE_CATEGORY_SCALAR:
        case TYPE_CATEGORY_ARRAY:
            if (n < MAX_DEFAULT_VARYINGS) {
                gnames[n] = program->name;
                out[n] = IsOut;
                items[n++] = formal;
            }
            break;
        case TYPE_CATEGORY_STRUCT:
            if (formal->properties & SYMB_SPLIT_VARYING) {
                for (leaf = formal->details.var.leaves; leaf; leaf = leaf->next) {
                    if (n < MAX_DEFAULT_VARYINGS) {
                        gnames[n] = program->name;
                        out[n] = IsOut;
                        items[n++] = leaf->symb;
                    }
                }
                break;
            }
            for (member = formal->type->str.members->symbols; member; member = member->next) {
                if (n < MAX_DEFAULT_VARYINGS && (IsOut || GetDomain(member->type) != TYPE_DOMAIN_UNIFORM)) {
                    gnames[n] = formal->type->str.tag;
                    out[n] = IsOut;
                    items[n++] = member;
                }
            }
            break;
        default:
            break;
        }
    }
    rettype = program->type->fun.rettype;
    if (GetCategory(rettype) == TYPE_CATEGORY_STRUCT) {
        for (member = rettype->str.members->symbols; member; member = member->next) {
            if (n < MAX_DEFAULT_VARYINGS) {
                gnames[n] = rettype->str.tag;
                out[n] = 1;
                items[n++] = member;
            }
        }
    } else if (!IsVoid(rettype) && program->details.fun.semantics && n < MAX_DEFAULT_VARYINGS) {
        retSymb = *program;         // "float4 main(...) : COLOR": its register is taken
        retSymb.type = rettype;
        retSymb.details.var.semantics = program->details.fun.semantics;
        gnames[n] = 0;
        out[n] = 1;
        items[n++] = &retSymb;
    }
retry:
    // those with a semantic first, then the others in order
    for (i = 0; i < n; i++) {
        if (items[i]->details.var.semantics) {
            boundOut[nbound] = out[i];
            bound[nbound++] = items[i];
        }
    }
    for (i = 0; i < n; i++) {
        if (items[i]->details.var.semantics || (gnames[i] && LookupBinding(gnames[i], items[i]->name)))
            continue;
        if ((GetCategory(items[i]->type) != TYPE_CATEGORY_SCALAR &&
             GetCategory(items[i]->type) != TYPE_CATEGORY_ARRAY) || lIsSampler(items[i]->type))
            continue;
        if (skipUnread && items[i]->flags != VARYING_NAMED) {
            items[i]->properties |= SYMB_DEFAULT_SEMANTIC;  // no register, and none missed
            continue;
        }
        lItem = *items[i];
        lItem.type = VaryingType(lItem.type);
        sem = Cg->theHAL->DefaultVaryingSemantic(&items[i]->loc, &lItem, out[i], bound, boundOut, nbound);
        if (sem < 0 && !skipUnread) {
            // Too few registers: only those the program names get one
            for (k = 0; k < n; k++) {
                if (items[k]->properties & SYMB_DEFAULT_SEMANTIC)
                    items[k]->details.var.semantics = 0;
                items[k]->properties &= ~SYMB_DEFAULT_SEMANTIC;
            }
            SetSymbolFlagsList(GlobalScope, 0);
            for (formal = program->details.fun.params; formal; formal = formal->next) {
                if (formal->properties & SYMB_SPLIT_VARYING)
                    formal->details.var.addr = 0;
            }
            lNoteNamed(program);
            for (formal = program->details.fun.params; formal; formal = formal->next) {
                if ((formal->properties & SYMB_SPLIT_VARYING) && formal->details.var.addr) {
                    for (leaf = formal->details.var.leaves; leaf; leaf = leaf->next)
                        leaf->symb->flags = VARYING_NAMED;      // used as a whole
                }
            }
            skipUnread = 1;
            nbound = 0;
            goto retry;
        }
        if (sem < 0) {
            SemanticError(&items[i]->loc, ERROR_S_PARAMETER_BINDING_ERROR,
                          GetAtomString(atable, items[i]->name));
            items[i]->properties |= SYMB_DEFAULT_SEMANTIC;  // reported: not again when bound
        }
        if (sem <= 0)
            continue;
        items[i]->details.var.semantics = sem;
        items[i]->properties |= SYMB_DEFAULT_SEMANTIC;
        boundOut[nbound] = out[i];
        bound[nbound++] = items[i];
    }
} // lAssignDefaultSemantics

/*
 * lBindVaryingVariable() - Bind a variable to $vin, $vout, or $uniform connector.
 *
 */

static Symbol *lBindVaryingVariable(Symbol *fVar, int gname, int IsOutVal, int IsStructMember,
                                    int structSemantics)
{
    Symbol lVarying = *fVar, *fSymb = &lVarying;
    int category, domain, qualifiers;
    Symbol *lSymb, *mSymb;
    BindingTree *ltree;
    Binding *lBind;
    Scope *lScope;
    int lname;

    lSymb = NULL;
    lVarying.type = VaryingType(fVar->type);
    if (IsOutVal && lIsDepth(lVarying.type, fVar->details.var.semantics))
        lVarying.type = GetStandardType(GetBase(lVarying.type), 0, 0);
    category = GetCategory(fSymb->type);
    domain = GetDomain(fSymb->type);
    qualifiers = GetQualifiers(fSymb->type);
    switch (category) {
    case TYPE_CATEGORY_SCALAR:
    case TYPE_CATEGORY_ARRAY:
        lScope = NULL;
        lname = 0;
        lBind = /* theHAL-> */ NewBinding(gname, fSymb->name);
        ltree = LookupBinding(gname, fSymb->name);
        if (fSymb->details.var.semantics) {
            if (ltree) {
                SemanticWarning(&fSymb->loc, WARNING_S_SEMANTICS_AND_BINDING,
                                GetAtomString(atable, fSymb->name));
            }
            lname = fSymb->details.var.semantics;
            if (Cg->theHAL->BindVaryingSemantic(&fSymb->loc, fSymb, lname, lBind, IsOutVal)) {
                if (lBind->none.properties & BIND_INPUT) {
                    if (IsOutVal) {
                        SemanticError(&fSymb->loc, ERROR_S_OUT_QUALIFIER_IN_SEMANTIC,
                                      GetAtomString(atable, fSymb->name));
                    }
                    lScope = Cg->theHAL->varyingIn->type->str.members;
                } else {
                    if (!IsOutVal) {
                        SemanticError(&fSymb->loc, ERROR_S_IN_QUALIFIER_OUT_SEMANTIC,
                                      GetAtomString(atable, fSymb->name));
                    }
                    lScope = Cg->theHAL->varyingOut->type->str.members;
                }
            } else {
                SemanticError(&fSymb->loc, ERROR_S_UNKNOWN_SEMANTICS,
                              GetAtomString(atable, fSymb->name));
            }
        } else {
            // If no semantics, check for #pragma bind directive.
            lname = fSymb->name;
            if (ltree) {
                if (Cg->theHAL->BindVaryingPragma(&fSymb->loc, fSymb, lBind, &ltree->binding, IsOutVal)) {
                    if (lBind->none.properties & BIND_UNIFORM) {
                        SemanticError(&fSymb->loc, ERROR_S_UNIF_BIND_TO_NON_UNIF_VAR,
                                      GetAtomString(atable, fSymb->name));
                    } else {
                        if (lBind->none.properties & BIND_INPUT) {
                            lScope = Cg->theHAL->varyingIn->type->str.members;
                        } else {
                            lScope = Cg->theHAL->varyingOut->type->str.members;
                        }
                    }
                } else {
                    SemanticError(&fSymb->loc, ERROR_S_INCOMPATIBLE_BIND_DIRECTIVE,
                                  GetAtomString(atable, fSymb->name));
                }
            } else {
                // If no semantics or #pragma bind, get default binding from profile if it allows them:
                if (Cg->theHAL->BindVaryingUnbound(&fSymb->loc, fSymb, lname, structSemantics, lBind, IsOutVal)) {
                    if (IsOutVal) {
                        lScope = Cg->theHAL->varyingOut->type->str.members;
                    } else {
                        lScope = Cg->theHAL->varyingIn->type->str.members;
                    }
                } else if (!(fSymb->properties & SYMB_DEFAULT_SEMANTIC)) {
                    SemanticError(&fSymb->loc, ERROR_S_SEMANTIC_NOT_DEFINED_VOUT,
                                  GetAtomString(atable, fSymb->name));
                }
            }
        }
        if (lScope) {
            lBind->none.lname = lname;
            fVar->details.var.bind = lBind;
            if (!(lBind->none.properties & BIND_HIDDEN)) {
                if (IsVaryingRows(fSymb->type) && fSymb->details.var.semantics) {
                    // A varying array or matrix: one connector member per element, each with the
                    // semantics of its own register.  Returns the first.
                    Symbol lElem = *fSymb;
                    Binding *eBind;
                    int k, esem;

                    lElem.type = fSymb->type->arr.eltype;
                    for (k = 0; k < fSymb->type->arr.numels; k++) {
                        esem = ArrayElementSemantic(lname, k);
                        eBind = NewBinding(gname, fSymb->name);
                        if (!Cg->theHAL->BindVaryingSemantic(&fSymb->loc, &lElem, esem, eBind, IsOutVal)) {
                            SemanticError(&fSymb->loc, ERROR_S_UNKNOWN_SEMANTICS,
                                          GetAtomString(atable, fSymb->name));
                            break;
                        }
                        eBind->none.lname = esem;
                        mSymb = lAddConnectorMember(&fSymb->loc, lScope, esem, lElem.type, eBind);
                        if (k == 0)
                            lSymb = mSymb;
                    }
                } else {
                    lSymb = lAddConnectorMember(&fSymb->loc, lScope, lname, fSymb->type, lBind);
                }
            }
        }
        break;
    case TYPE_CATEGORY_STRUCT:
        SemanticError(&fSymb->loc, ERROR_S_NESTED_SEMANTIC_STRUCT,
                      GetAtomString(atable, fSymb->name));
        break;
    default:
        SemanticError(&fSymb->loc, ERROR_S_ILLEGAL_PARAM_TO_MAIN,
                      GetAtomString(atable, fSymb->name));
        break;
    }
    return lSymb;
} // lBindVaryingVariable

/*
 * lVerifyConnectorDirection() - Verify that this connector name is valid for the current
 *         profile and is of the appropriate direction.
 */

static void lVerifyConnectorDirection(SourceLoc *loc, int semantics, int IsOutParam)
{
    int cid, uses;

    // If connector semantics present make sure that connector direction matches parameter's:

    if (semantics) {
        cid = Cg->theHAL->GetConnectorID(semantics);
        if (cid) {
            uses = Cg->theHAL->GetConnectorUses(cid, Cg->theHAL->pid);
            if (IsOutParam) {
                if (!(uses & CONNECTOR_IS_OUTPUT))
                    SemanticError(loc, ERROR_S_CONNECT_FOR_INPUT,
                                  GetAtomString(atable, semantics));
            } else {
                if (!(uses & CONNECTOR_IS_INPUT))
                    SemanticError(loc, ERROR_S_CONNECT_FOR_OUTPUT,
                                  GetAtomString(atable, semantics));
            }
        } else {
            SemanticError(loc, ERROR_S_CONNECTOR_TYPE_INVALID,
                          GetAtomString(atable, semantics));
        }
    }
} // lVerifyConnectorDirection

/*
 * lConnectVarying() - Bind a varying (a parameter, a member of a struct) and copy it from its
 *         $vin member at the start of the program, or to its $vout member at the end. fExpr is
 *         the program's variable for it.
 */

static void lConnectVarying(Symbol *program, Symbol *fSymb, expr *fExpr, int gname, int IsOut,
                            int IsStructMember, int structSemantics, StmtList *instmts,
                            StmtList *outstmts)
{
    Symbol *lSymb;
    Binding *lBind;
    expr *cExpr;
    int len, rlen;

    lSymb = lBindVaryingVariable(fSymb, gname, IsOut, IsStructMember, structSemantics);
    if (!lSymb || !(lBind = lSymb->details.var.bind) || (lBind->none.properties & BIND_HIDDEN))
        return;
    if (IsScalar(fSymb->type) || IsVector(fSymb->type, &len)) {
        if (lBind->none.properties & BIND_INPUT) {
            // Assign $vin member to bound variable:
            cExpr = GenMemberReference((expr *) NewSymbNode(VARIABLE_OP, Cg->theHAL->varyingIn), lSymb);
            if (IsVector(lSymb->type, &rlen))
                cExpr = GenConvertVectorLength(cExpr, GetBase(lSymb->type), rlen, len);
            cExpr = lConvertVarying(cExpr, fSymb->type);
            AppendStatements(instmts, NewSimpleAssignmentStmt(&program->loc, fExpr, cExpr, 0));
        } else {
            // Assign bound variable to $vout member:
            cExpr = GenMemberReference((expr *) NewSymbNode(VARIABLE_OP, Cg->theHAL->varyingOut), lSymb);
            if (!(fExpr = DepthValue(&program->loc, fExpr, lSymb->type)))
                return;
            fExpr = lConvertVarying(fExpr, lSymb->type);
            if (IsVector(lSymb->type, &rlen))
                fExpr = GenConvertVectorLength(fExpr, GetBase(lSymb->type), len, rlen);
            AppendStatements(outstmts, NewSimpleAssignmentStmt(&program->loc, cExpr, fExpr, 0));
        }
    } else if (IsVaryingRows(fSymb->type) && fSymb->details.var.semantics) {
        lAppendArrayCopies(&program->loc, fExpr, fSymb, lBind, instmts, outstmts);
    } else {
        FatalError("Parameter of unsupported type");
        // xxx
    }
} // lConnectVarying

/*
 * lIsVaryingSemantic() - Is this the name of one of the profile's varyings (TEXCOORD1), not of
 *         a texture unit or something unknown ("struct prev p : TEXUNIT1")?
 */

static int lIsVaryingSemantic(int semantics)
{
    char root[128];
    int index, ii;

    HasNumericSuffix(GetAtomString(atable, semantics), root, sizeof(root), &index);
    for (ii = 0; ii < Cg->theHAL->numSemantics; ii++) {
        if (!strcmp(root, Cg->theHAL->semantics[ii].sname))
            return 1;
    }
    return 0;
} // lIsVaryingSemantic

/*
 * lSplitVaryings() - "main(I a, I b)" with members of I given no semantic: each parameter's are
 *         varyings of their own, but the members' symbols, which keep a varying's semantic and
 *         register, belong to the type. So the members of the second become variables of the
 *         program, "b.c" (as a uniform struct's: details.var.leaves), and so do those of a
 *         parameter of the type the program returns. And those of a parameter with a semantic,
 *         "O a : TEXCOORD2": they take the registers from there on, one after the other.
 */

static void lSplitVaryings(Symbol *program)
{
    Symbol *formal, *other, *member, *lSymb;
    SymbolList **lTail;
    Type *lType, *rettype = program->type->fun.rettype;
    char name[512];
    int next;

    for (formal = program->details.fun.params; formal; formal = formal->next) {
        if (GetDomain(formal->type) == TYPE_DOMAIN_UNIFORM || !IsStruct(formal->type))
            continue;
        for (other = program->details.fun.params; other != formal; other = other->next) {
            if (IsStruct(other->type) && GetDomain(other->type) != TYPE_DOMAIN_UNIFORM &&
                other->type->str.members == formal->type->str.members)
                break;
        }
        if (other == formal && !formal->details.var.semantics &&
            !(IsStruct(rettype) && rettype->str.members == formal->type->str.members))
            continue;
        for (member = formal->type->str.members->symbols; member; member = member->next) {
            if (!member->details.var.semantics && !lIsSampler(member->type) &&
                GetDomain(member->type) != TYPE_DOMAIN_UNIFORM)
                break;
        }
        if (!member)
            continue;
        lTail = &formal->details.var.leaves;
        next = 0;
        for (member = formal->type->str.members->symbols; member; member = member->next) {
            if (lIsSampler(member->type) || GetDomain(member->type) == TYPE_DOMAIN_UNIFORM)
                continue;
            snprintf(name, sizeof(name), "%s.%s", GetAtomString(atable, formal->name),
                     GetAtomString(atable, member->name));
            lType = member->type;
            lSymb = DefineVar(&formal->loc, program->details.fun.locals, LookUpAddString(atable, name), lType);
            lSymb->details.var.semantics = member->details.var.semantics;
            if (!lSymb->details.var.semantics && formal->details.var.semantics &&
                lIsVaryingSemantic(formal->details.var.semantics)) {
                lSymb->details.var.semantics = ArrayElementSemantic(formal->details.var.semantics, next);
                next += IsVaryingRows(lType) ? lType->arr.numels : 1;
            }
            *lTail = (SymbolList *) malloc(sizeof(SymbolList));
            (*lTail)->next = NULL;
            (*lTail)->symb = lSymb;
            lTail = &(*lTail)->next;
        }
        formal->properties |= SYMB_SPLIT_VARYING;
    }
} // lSplitVaryings

/*
 * lAddProgramParameter() - Make a global varying (lDefineGlobalVarying) one more parameter of the
 *         program.
 */

static void lAddProgramParameter(Symbol *program, Symbol *fSymb)
{
    Symbol **lTail;

    for (lTail = &program->details.fun.params; *lTail; lTail = &(*lTail)->next)
        ;
    *lTail = fSymb;
    fSymb->next = NULL;
} // lAddProgramParameter

/* The copy between a global varying's variable and its parameter of the program. */
static stmt *lCopyGlobalVarying(Symbol *program, Scope *fScope, Symbol *param, int IsOut)
{
    expr *lGlobal = GenSymb(LookUpLocalSymbol(fScope, param->name)), *lParam = GenSymb(param);

    return NewSimpleAssignmentStmt(&program->loc, IsOut ? lParam : lGlobal, IsOut ? lGlobal : lParam, 1);
} // lCopyGlobalVarying

/*
 * BuildSemanticStructs() - Build the three global semantic type structure,  Check main for
 *         type errors in its arguments.
 */

void BuildSemanticStructs(SourceLoc *loc, Scope *fScope, Symbol *program)
{
    int units;
    int category, domain, qualifiers;
    Scope *vinScope, *voutScope, *lScope;
    Type *vinType, *voutType;
    Symbol *vinVar, *voutVar;
    int vinTag, voutTag;
    Symbol *formal, *member, *lSymb;
    Type *lType, *rettype;
    StmtList instmts, outstmts;
    int IsOutParam;
    SymbolList **lTail, *lList;

    // Define pseudo type structs for semantics:

    vinScope = NewScope();
    vinScope->HasSemantics = 1;
    vinScope->level = 1;
    vinScope->IsStructScope = 1;
    voutScope = NewScope();
    voutScope->HasSemantics = 1;
    voutScope->level = 1;
    voutScope->IsStructScope = 1;

    vinTag = AddAtom(atable, "$vin");
    vinType = StructHeader(loc, fScope, 0, vinTag);
    vinType->str.members = vinScope;
    Cg->theHAL->varyingIn = vinVar = DefineVar(loc, fScope, vinTag, vinType);
    //vinTypedef = DefineTypedef(loc, fScope, vinTag, vinType); // Not sure this is neessary
    voutTag = AddAtom(atable, "$vout");
    voutType = StructHeader(loc, fScope, 0, voutTag);
    voutType->str.members = voutScope;
    Cg->theHAL->varyingOut = voutVar = DefineVar(loc, fScope, voutTag, voutType);
    //voutTypedef = DefineTypedef(loc, fScope, voutTag, voutType); // Not sure this is neessary

    instmts.first = instmts.last = NULL;
    outstmts.first = outstmts.last = NULL;

    // A sampler is a uniform, declared so or not

    for (formal = program->details.fun.params; formal; formal = formal->next) {
        if (lIsSampler(formal->type) && !(GetQualifiers(formal->type) & TYPE_QUALIFIER_OUT)) {
            formal->type = DupType(formal->type);
            formal->type->properties = (formal->type->properties & ~TYPE_DOMAIN_MASK) | TYPE_DOMAIN_UNIFORM;
        }
    }

    for (lList = fScope->varyings; lList; lList = lList->next)
        lAddProgramParameter(program, lList->symb);
    lSplitVaryings(program);
    lAssignDefaultSemantics(program);
    for (lList = fScope->varyings; lList; lList = lList->next) {
        if (GetQualifiers(lList->symb->type) & TYPE_QUALIFIER_OUT)
            AppendStatements(&outstmts, lCopyGlobalVarying(program, fScope, lList->symb, 1));
    }

    // Walk list of formals creating semantic struct members for all parameters:

    formal = program->details.fun.params;
    while (formal) {
        category = GetCategory(formal->type);
        domain = GetDomain(formal->type);
        qualifiers = GetQualifiers(formal->type);
        if ((qualifiers & TYPE_QUALIFIER_INOUT) == TYPE_QUALIFIER_INOUT)
            SemanticError(&formal->loc, ERROR_S_MAIN_PARAMS_CANT_BE_INOUT,
                          GetAtomString(atable, formal->name));
        if (domain == TYPE_DOMAIN_UNIFORM) {
            if (qualifiers & TYPE_QUALIFIER_OUT) {
                SemanticError(&formal->loc, ERROR_S_UNIFORM_ARG_CANT_BE_OUT,
                              GetAtomString(atable, formal->name));
            }
            switch (category) {
            case TYPE_CATEGORY_SCALAR:
            case TYPE_CATEGORY_ARRAY:
            case TYPE_CATEGORY_STRUCT:
                if (lBindUniformVariable(formal, program->name, 1) && formal->details.var.init)
                    lAddDefault(formal);
                break;
            default:
                SemanticError(&formal->loc, ERROR_S_ILLEGAL_PARAM_TO_MAIN,
                              GetAtomString(atable, formal->name));
                break;
            }
        } else {
            IsOutParam = (qualifiers & TYPE_QUALIFIER_OUT) != 0;
            switch (category) {
            case TYPE_CATEGORY_SCALAR:
            case TYPE_CATEGORY_ARRAY:
                lConnectVarying(program, formal, GenSymb(formal), program->name, IsOutParam, 0, 0,
                                &instmts, &outstmts);
                break;
            case TYPE_CATEGORY_STRUCT:
                lType = formal->type;
                lVerifyConnectorDirection(&formal->loc, lType->str.semantics, IsOutParam);
                lScope = lType->str.members;
                member = lScope->symbols;
                for (lTail = &formal->details.var.leaves; *lTail; lTail = &(*lTail)->next) {
                    // (one split: its members' own variables)
                    lConnectVarying(program, (*lTail)->symb, GenSymb((*lTail)->symb), program->name,
                                    IsOutParam, 0, 0, &instmts, &outstmts);
                }
                units = 0;
                while (member) {
                    if ((lIsSampler(member->type) || GetDomain(member->type) == TYPE_DOMAIN_UNIFORM) &&
                        !IsOutParam) {
                        // a sampler or a "uniform" member in a struct of varyings: a uniform of
                        // its own, "i.tex"
                        char name[512];
                        Type *mType;
                        int semantics, count;

                        snprintf(name, sizeof(name), "%s.%s", GetAtomString(atable, formal->name),
                                 GetAtomString(atable, member->name));
                        // (with the unit the struct's semantic names, "i : TEXUNIT1")
                        semantics = member->details.var.semantics;
                        if (!semantics && lIsSampler(member->type) && formal->details.var.semantics &&
                            !lIsVaryingSemantic(formal->details.var.semantics)) {
                            semantics = ArrayElementSemantic(formal->details.var.semantics, units);
                            for (count = 1, mType = member->type; IsCategory(mType, TYPE_CATEGORY_ARRAY); mType = mType->arr.eltype)
                                count *= mType->arr.numels;
                            units += count;
                        }
                        lAddUniformLeaves(formal, name, member->type, semantics,
                                          program->name, 1, &lTail);
                        member = member->next;
                        continue;
                    }
                    if (!(formal->properties & SYMB_SPLIT_VARYING))
                        lConnectVarying(program, member,
                                        GenMemberReference((expr *) NewSymbNode(VARIABLE_OP, formal), member),
                                        lType->str.tag, IsOutParam, 1, lType->str.semantics,
                                        &instmts, &outstmts);
                    member = member->next;
                }
                break;
            default:
                SemanticError(&formal->loc, ERROR_S_ILLEGAL_PARAM_TO_MAIN,
                              GetAtomString(atable, formal->name));
                break;
            }
        }
        formal = formal->next;
    }

    for (lList = fScope->varyings; lList; lList = lList->next) {
        if (!(GetQualifiers(lList->symb->type) & TYPE_QUALIFIER_OUT))
            AppendStatements(&instmts, lCopyGlobalVarying(program, fScope, lList->symb, 0));
    }

    // Add return value's semantics to the $vout connector:

    lType = program->type;
    rettype = lType->fun.rettype;
    category = GetCategory(rettype);
    if (!IsVoid(rettype)) {
        if (category == TYPE_CATEGORY_STRUCT) {
            lVerifyConnectorDirection(&program->loc, rettype->str.semantics, 1);
            lScope = rettype->str.members;
            member = lScope->symbols;
            while (member) {
                lSymb = lBindVaryingVariable(member, rettype->str.tag, 1, 1,
                                             rettype->str.semantics);
                member = member->next;
            }
        } else if (program->details.fun.semantics &&
                   (category == TYPE_CATEGORY_SCALAR || category == TYPE_CATEGORY_ARRAY)) {
            // "float4 main(...) : COLOR": a variable named after the program stands for the
            // return value and is bound like an out parameter; return statements assign its
            // $vout member (see BuildProgramReturnAssignments).
            lSymb = NewSymbol(&program->loc, fScope, program->name, rettype, VARIABLE_S);
            lSymb->details.var.semantics = program->details.fun.semantics;
            program->details.fun.retVar = lSymb;
            lBindVaryingVariable(lSymb, program->name, 1, 0, 0);
        } else {
            SemanticError(&program->loc, ERROR_S_PROGRAM_MUST_RETURN_STRUCT,
                          GetAtomString(atable, program->name));
        }
    }

    // Set the output connector variety:

    voutType->str.variety = Cg->theHAL->outcid;

    // Append initial and final assignment statements to beginning and end of main (the final
    // ones after every path: early returns lowered first):

    LowerEarlyReturns(program);

    program->details.fun.statements = ConcatStmts(instmts.first, program->details.fun.statements);
    program->details.fun.statements = ConcatStmts(program->details.fun.statements, outstmts.first);

} // BuildSemanticStructs


void BindDefaultSemantic(Symbol *lSymb, int category, int gname)
{
    switch (category) {
    case TYPE_CATEGORY_SCALAR:
    case TYPE_CATEGORY_ARRAY:
    case TYPE_CATEGORY_STRUCT:
        gname = 0;
        if (lBindUniformVariable(lSymb, gname, 0) && lSymb->details.var.init)
            lAddDefault(lSymb);
        break;
    default:
        SemanticError(&lSymb->loc, ERROR_S_NON_STATIC_GLOBAL_TYPE_ERR,
                      GetAtomString(atable, lSymb->name));
    }
    lSymb->properties &= ~SYMB_NEEDS_BINDING;
} // BindDefaultSemantic
