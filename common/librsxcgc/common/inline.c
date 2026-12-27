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
// inline.c
//

#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "slglobals.h"

struct InlineFunData_Rec {
    Scope *superGlobalScope;
    Scope *globalScope;
    Scope *masterScope;
    Scope *calleeScope;
    int *nextFunInlineIndex;
    int *nextTempIndex;
    int funInlineIndex;
    int funIndex;
    StmtList statements;
    void *scratch;
};

static void AddComment(InlineFunData *fFunData, SourceLoc *loc, const char *str)
{
    stmt *lStmt;

    lStmt = (stmt *) NewCommentStmt(Cg->pLastSourceLoc, str);
    AppendStatements(&fFunData->statements, lStmt);
} // AddComment

stmt *DuplicateStatementTree(stmt *fStmt)
{
    stmt *lStmt, *mStmt, *nStmt, *pStmt, *headStmt, *lastStmt;
    expr *lExpr;

    headStmt = NULL;
    while (fStmt) {
        switch (fStmt->commonst.kind) {
        case EXPR_STMT:
            lExpr = DupExpr(fStmt->exprst.exp);
            lStmt = (stmt *) NewExprStmt(&fStmt->commonst.loc, lExpr);
            break;
        case IF_STMT:
            lExpr = DupExpr(fStmt->ifst.cond);
            mStmt = DuplicateStatementTree(fStmt->ifst.thenstmt);
            nStmt = DuplicateStatementTree(fStmt->ifst.elsestmt);
            lStmt = (stmt *) NewIfStmt(&fStmt->commonst.loc, lExpr, mStmt, nStmt);
            break;
        case WHILE_STMT:
        case DO_STMT:
            lExpr = DupExpr(fStmt->whilest.cond);
            mStmt = DuplicateStatementTree(fStmt->whilest.body);
            lStmt = (stmt *) NewWhileStmt(&fStmt->commonst.loc, fStmt->whilest.kind, lExpr, mStmt);
            break;
        case FOR_STMT:
            mStmt = DuplicateStatementTree(fStmt->forst.init);
            lExpr = DupExpr(fStmt->forst.cond);
            nStmt = DuplicateStatementTree(fStmt->forst.step);
            pStmt = DuplicateStatementTree(fStmt->forst.body);
            lStmt = (stmt *) NewForStmt(&fStmt->commonst.loc, mStmt, lExpr, nStmt, pStmt);
            break;
        case BLOCK_STMT:
            mStmt = DuplicateStatementTree(fStmt->blockst.body);
            lStmt = (stmt *) NewBlockStmt(&fStmt->commonst.loc, mStmt);
            break;
        case RETURN_STMT:
            lExpr = DupExpr(fStmt->exprst.exp);
            lStmt = (stmt *) NewReturnStmt(&fStmt->commonst.loc, NULL, lExpr);
            break;
        case DISCARD_STMT:
            lExpr = DupExpr(fStmt->discardst.cond);
            lStmt = (stmt *) NewDiscardStmt(&fStmt->commonst.loc, lExpr);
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
            assert(!"DuplicateStatementTree() - not yet finished");
            break;
        }
        if (headStmt) {
            lastStmt->commonst.next = lStmt;
        } else {
            headStmt = lStmt;
        }
        lastStmt = lStmt;
        fStmt = fStmt->commonst.next;
    }
    return headStmt;
} // DuplicateStatementTree

/*
 * ConvertReturnStatement() - Convert return statements into assignments.
 *
 */

static stmt *ConvertReturnStatement(stmt *fStmt, void *arg1, int arg2)
{
    stmt *lStmt;
    Symbol *retSymb;
    expr *lExpr;

    if (fStmt) {
        switch (fStmt->commonst.kind) {
        case RETURN_STMT:
            if (arg1) {
                retSymb = (Symbol *) arg1;
                lExpr = (expr *) NewSymbNode(VARIABLE_OP, retSymb);
                lStmt = NewSimpleAssignmentStmt(Cg->pLastSourceLoc, lExpr, fStmt->exprst.exp, 1);
            } else {
                lStmt = NULL;
            }
            break;
        default:
            lStmt = fStmt;
            break;
        }
    } else {
        lStmt = NULL;
    }
    return lStmt;
} // ConvertReturnStatement

#define NOT_DUPLICATED          0
#define ALREADY_DUPLICATED      1
#define IN_MASTER_SCOPE         2
#define IN_GLOBAL_SCOPE         3
#define IN_SUPER_GLOBAL_SCOPE   4

/*
 * Symbol.flags while functions are expanded: where the symbol is (NOT_DUPLICATED for a function's
 * local), and above that what it is for the call being expanded, with the number of the call: what
 * an earlier call set no longer counts, and the symbols are marked only once (lMarkScopes).
 */

static int lCallNumber;     // 0: not marked yet

static int lGetMark(const Symbol *fSymb)
{
    return fSymb->flags >> 6 == lCallNumber ? (fSymb->flags >> 3) & 7 : fSymb->flags & 7;
} // lGetMark

static void lSetMark(Symbol *fSymb, int fMark)
{
    fSymb->flags = lCallNumber << 6 | fMark << 3 | (fSymb->flags & 7);
} // lSetMark

static void lMarkScopes(InlineFunData *fFunData)
{
    if (!lCallNumber) {
        SetSymbolFlagsList(ScopeList/*GlobalScope*/, NOT_DUPLICATED);
        SetSymbolFlags(fFunData->masterScope->symbols, IN_MASTER_SCOPE);
        SetSymbolFlags(fFunData->globalScope->symbols, IN_GLOBAL_SCOPE);
        SetSymbolFlags(fFunData->superGlobalScope->symbols, IN_SUPER_GLOBAL_SCOPE);
    }
    lCallNumber++;
} // lMarkScopes

/*
 * ConvertLocalReferences() - Convert return statements into assignments.  Assume that this
 *         can be done in place since we're working with a copy of the original symb structs.
 *
 */

static expr *ConvertLocalReferences(expr *fExpr, void *arg1, int arg2)
{
    InlineFunData *lFunData = (InlineFunData *) arg1;
    expr *lExpr = fExpr;
    Symbol *lSymb, *nSymb;
    Type *lType;
    int qualifiers;
    int name, root, ii;

    lExpr = fExpr;
    if (fExpr) {
        switch (fExpr->common.kind) {
        case SYMB_N:
            lSymb = lExpr->sym.symbol;
            if (fExpr->sym.op == VARIABLE_OP && lSymb->kind == VARIABLE_S) {
                switch (lGetMark(lSymb)) {
                case NOT_DUPLICATED:
                    name = GetNumberedAtom(GetAtomString(atable, lSymb->name), lFunData->funInlineIndex, 4, '-');
                    // the function's blocks may each have a variable of this name: a number more
                    root = name;
                    for (ii = 1; LookUpLocalSymbol(lFunData->masterScope, name); ii++)
                        name = GetNumberedAtom(GetAtomString(atable, root), ii, 3, '-');
                    // Remove qualifiers if any present:
                    lType = lSymb->type;
                    qualifiers = GetQualifiers(lType);
                    if (qualifiers) {
                        lType = DupType(lType);
                        ClearTypeMisc(lType, TYPE_QUALIFIER_MASK);
                    }
                    nSymb = DefineVar(&lSymb->loc, lFunData->masterScope, name, lType);
                    nSymb->properties = lSymb->properties;
                    if (IsUniformStructType(lType))
                        nSymb->properties &= ~SYMB_IS_PARAMETER;    // (split: a program's own local)
                    nSymb->flags = IN_MASTER_SCOPE;
                    // a const table has its values here, not in assignments:
                    nSymb->details.var.consttable = lSymb->details.var.consttable;
                    lSymb->tempptr = (void *) nSymb;
                    lSetMark(lSymb, ALREADY_DUPLICATED);
                    break;
                case IN_MASTER_SCOPE:
                case IN_GLOBAL_SCOPE:
                case IN_SUPER_GLOBAL_SCOPE:
                    nSymb = lSymb;
                    break;
                case ALREADY_DUPLICATED:
                    nSymb = (Symbol *) lSymb->tempptr;
                    break;
                default:
                    FatalError("Bad scope in ConvertLocalReferences()");
                    break;
                }
                lExpr->sym.symbol = nSymb;
            }
            break;
        case CONST_N:
        case UNARY_N:
        case BINARY_N:
        case TRINARY_N:
            break;
        case DECL_N:
        default:
            assert(!"bad kind to ConvertLocalReferences()");
            break;
        }
    }
    return lExpr;
} // ConvertLocalReferences

/*
 * lIsPath() - Is this expression a variable, a member of one or an element at a constant or
 *         variable index: one that can be used in place of a parameter?
 */

static int lIsPath(expr *fExpr)
{
    switch (fExpr->common.kind) {
    case SYMB_N:
        return fExpr->sym.op == VARIABLE_OP;
    case BINARY_N:
        if (fExpr->bin.op == MEMBER_SELECTOR_OP)
            return lIsPath(fExpr->bin.left);
        if (fExpr->bin.op == ARRAY_INDEX_OP)
            return lIsPath(fExpr->bin.left) &&
                   (fExpr->bin.right->common.kind == CONST_N ||
                    (fExpr->bin.right->common.kind == SYMB_N && fExpr->bin.right->sym.op == VARIABLE_OP));
        return 0;
    default:
        return 0;
    }
} // lIsPath

typedef struct WrittenVars_Rec {
    Symbol *a, *b;
    int found;
} WrittenVars;

/* The variable an expression that can be assigned to belongs to, or NULL. */
static Symbol *lRootVariable(expr *fExpr)
{
    while (fExpr && fExpr->common.kind != SYMB_N) {
        if (fExpr->common.kind == UNARY_N)
            fExpr = fExpr->un.arg;
        else if (fExpr->common.kind == BINARY_N)
            fExpr = fExpr->bin.left;
        else
            return NULL;
    }
    return fExpr && fExpr->sym.op == VARIABLE_OP ? fExpr->sym.symbol : NULL;
} // lRootVariable

/* PostApplyToExpressions function: is a or b of WrittenVars assigned, or given to a function
   that may assign it? */
static expr *lFindWrite(expr *fExpr, void *arg1, int arg2)
{
    WrittenVars *lVars = (WrittenVars *) arg1;
    Symbol *lSymb = NULL;
    TypeList *lFormal;
    expr *lActual;

    if (fExpr->common.kind == UNARY_N &&
        (fExpr->un.op == PREINC_OP || fExpr->un.op == PREDEC_OP || fExpr->un.op == POSTINC_OP || fExpr->un.op == POSTDEC_OP)) {
        lSymb = lRootVariable(fExpr->un.arg);
    } else if (fExpr->common.kind == BINARY_N) {
        switch (fExpr->bin.op) {
        case ASSIGN_OP: case ASSIGN_V_OP: case ASSIGN_GEN_OP: case ASSIGNMINUS_OP: case ASSIGNMOD_OP:
        case ASSIGNPLUS_OP: case ASSIGNSLASH_OP: case ASSIGNSTAR_OP: case ASSIGN_MASKED_KV_OP:
            lSymb = lRootVariable(fExpr->bin.left);
            break;
        case FUN_CALL_OP:
            if (fExpr->bin.left->common.kind != SYMB_N || !IsFunction(fExpr->bin.left->sym.symbol))
                break;
            lFormal = fExpr->bin.left->sym.symbol->type->fun.paramtypes;
            for (lActual = fExpr->bin.right; lActual && lFormal; lActual = lActual->bin.right, lFormal = lFormal->next) {
                if ((GetQualifiers(lFormal->type) & TYPE_QUALIFIER_OUT) ||
                    (lFormal == fExpr->bin.left->sym.symbol->type->fun.paramtypes &&
                     (fExpr->bin.left->sym.symbol->properties & SYMB_IS_METHOD))) {
                    lSymb = lRootVariable(lActual->bin.left);
                    if (lSymb && (lSymb == lVars->a || lSymb == lVars->b))
                        lVars->found = 1;
                }
            }
            return fExpr;
        default:
            break;
        }
    }
    if (lSymb && (lSymb == lVars->a || lSymb == lVars->b))
        lVars->found = 1;
    return fExpr;
} // lFindWrite

/*
 * lUsedInPlace() - Is the actual parameter used in place of the formal one (not copied)? So is
 *         the object a method is called on ("this"): what the method assigns to its members,
 *         the object keeps. And a struct passed for an interface, whose calls through it are
 *         then calls of its own methods (ResolveInterfaceCalls).
 */

static int lUsedInPlace(Symbol *fFormal, expr *fActual)
{
    Type *lType = fFormal->type;

    if (IsUnsizedArray(lType))
        return fFormal->details.var.inPlace;

    if (GetQualifiers(lType) & TYPE_QUALIFIER_OUT)
        return 0;
    while (IsCategory(lType, TYPE_CATEGORY_ARRAY))
        lType = lType->arr.eltype;      // an array of interfaces too
    if (!(fFormal->properties & SYMB_IS_THIS) &&
        !(IsCategory(lType, TYPE_CATEGORY_STRUCT) && lType->str.unqualifiedtype &&
          lType->str.unqualifiedtype->str.IsInterface))
        return 0;
    return lIsPath(fActual);
} // lUsedInPlace

typedef struct InPlace_Rec {
    Symbol *formal;
    expr *actual;
} InPlace;

static expr *lReplaceFormal(expr *fExpr, void *arg1, int arg2)
{
    InPlace *lInPlace = (InPlace *) arg1;

    if (fExpr->common.kind == SYMB_N && fExpr->sym.op == VARIABLE_OP &&
        fExpr->sym.symbol == lInPlace->formal)
    {
        return DupExpr(lInPlace->actual);
    }
    // an element of an array of structs used for one of interfaces: such a struct
    if (fExpr->common.kind == BINARY_N && fExpr->bin.op == ARRAY_INDEX_OP && IsStruct(fExpr->common.type) &&
        IsCategory(fExpr->bin.left->common.type, TYPE_CATEGORY_ARRAY) &&
        IsStruct(fExpr->bin.left->common.type->arr.eltype) &&
        !IsSameUnqualifiedType(fExpr->common.type, fExpr->bin.left->common.type->arr.eltype))
        fExpr->common.type = fExpr->bin.left->common.type->arr.eltype;
    return fExpr;
} // lReplaceFormal

/* PostApplyToExpressions function: a variable in the expression arg1 keeps its symbol
   (ConvertLocalReferences). */
static expr *lKeepVariable(expr *fExpr, void *arg1, int arg2)
{
    expr *lExpr = (expr *) arg1;

    if (fExpr->common.kind != SYMB_N || fExpr->sym.op != VARIABLE_OP || fExpr->sym.symbol->kind != VARIABLE_S)
        return fExpr;
    while (lExpr->common.kind == BINARY_N) {        // (a path: lIsPath)
        if (lExpr->bin.op == ARRAY_INDEX_OP && lExpr->bin.right->common.kind == SYMB_N &&
            lExpr->bin.right->sym.symbol == fExpr->sym.symbol)
            lSetMark(fExpr->sym.symbol, IN_MASTER_SCOPE);
        lExpr = lExpr->bin.left;
    }
    if (lExpr->common.kind == SYMB_N && lExpr->sym.symbol == fExpr->sym.symbol &&
        lGetMark(fExpr->sym.symbol) == NOT_DUPLICATED)
        lSetMark(fExpr->sym.symbol, IN_MASTER_SCOPE);
    return fExpr;
} // lKeepVariable

/* PostApplyToExpressions function: the type of the variable arg1, wherever it is named. */
static expr *lSetFormalType(expr *fExpr, void *arg1, int arg2)
{
    if (fExpr->common.kind == SYMB_N && fExpr->sym.op == VARIABLE_OP && fExpr->sym.symbol == (Symbol *) arg1)
        fExpr->common.type = fExpr->sym.symbol->type;
    return fExpr;
} // lSetFormalType

static int lIsInterface(Type *fType);

/*
 * lGiveSize() - A parameter "float x[]" of a call (body is the function's, a copy for the call):
 *         "x.length" is the argument's, and the argument is used in its place, if nothing in the
 *         function changes the one or the other; else x is an array of the argument's size.
 */

static void lGiveSize(Symbol *funSymb, stmt *body, Symbol *fFormal, expr *fActual, Scope *fGlobals)
{
    Type *lType = fActual->common.type;
    WrittenVars lVars;
    InPlace lInPlace;
    Symbol *lRoot, *lSymb;
    int HasThis = 0, IsCopied;

    if (fFormal->details.var.length) {
        lInPlace.formal = fFormal->details.var.length;
        lInPlace.actual = GenIntConst(lType->arr.numels);
        PostApplyToExpressions(lReplaceFormal, body, &lInPlace, 0);
    }
    for (lSymb = funSymb->details.fun.params; lSymb; lSymb = lSymb->next) {
        if (lSymb->properties & SYMB_IS_THIS)
            HasThis = 1;
    }
    lRoot = lIsPath(fActual) ? lRootVariable(fActual) : NULL;
    lVars.a = fFormal;
    lVars.b = NULL;
    lVars.found = 0;
    PostApplyToExpressions(lFindWrite, body, &lVars, 0);
    IsCopied = !lRoot || lVars.found;
    if (!IsCopied && GetDomain(lRoot->type) != TYPE_DOMAIN_UNIFORM && !lRoot->details.var.consttable) {
        // a variable the function may change by its own name: a global one, or the object of a
        // method
        lVars.a = lRoot;
        PostApplyToExpressions(lFindWrite, body, &lVars, 0);
        IsCopied = lVars.found || HasThis ||
                   (LookUpLocalSymbol(fGlobals, lRoot->name) == lRoot && lRoot->storageClass == SC_STATIC);
    }
    for (lType = fFormal->type; IsCategory(lType, TYPE_CATEGORY_ARRAY); lType = lType->arr.eltype)
        ;
    if (lIsInterface(lType))
        IsCopied = !lRoot;          // (as lUsedInPlace)
    lType = fActual->common.type;
    fFormal->details.var.inPlace = !IsCopied;
    if (!IsCopied)
        return;
    // an array of its own
    fFormal->type = DupType(fFormal->type);
    fFormal->type->arr.numels = lType->arr.numels;
    fFormal->type->arr.size = Cg->theHAL->GetSizeof(fFormal->type);
    PostApplyToExpressions(lSetFormalType, body, fFormal, 0);
} // lGiveSize

/*
 * ExpandInlineFunction() - Expand a function inline by duplicating it's statements.
 *
 */

static void ExpandInlineFunction(InlineFunData *fFunData, Symbol *funSymb, Symbol *retSymb, expr *fActuals)
{
    stmt *body;
    stmt *nStmt;
    expr *lExpr, *lActual;
    Symbol *lFormal;
    Type *lUnsized;
    TypeList *lParam;
    StmtList newStmts;

    // Bump function counter:

    fFunData->funInlineIndex = (*fFunData->nextFunInlineIndex)++;

    // Duplicate the body of the function:

    body = DuplicateStatementTree(funSymb->details.fun.statements);

    // Change return statements into assignments:

    body = PostApplyToStatements(ConvertReturnStatement, body, retSymb, 0);

    // Use the actual parameters that are used in place (lUsedInPlace): their symbols are the
    // caller's, which the renaming below leaves alone

    lFormal = funSymb->details.fun.params;
    lActual = fActuals;
    while (lFormal) {
        lUnsized = IsUnsizedArray(lFormal->type) ? lFormal->type : NULL;
        if (lUnsized)
            lGiveSize(funSymb, body, lFormal, lActual->bin.left, fFunData->globalScope);
        if (lUnsized ? lFormal->details.var.inPlace : lUsedInPlace(lFormal, lActual->bin.left)) {
            InPlace lInPlace;

            lInPlace.formal = lFormal;
            lInPlace.actual = lActual->bin.left;
            PostApplyToExpressions(lReplaceFormal, body, &lInPlace, 0);
        }
        lFormal = lFormal->next;
        lActual = lActual->bin.right;
    }

    // Add numbered copies of expanded function's local variables to current scope,
    // and convert any references in copied body of function to new symbols:

    lMarkScopes(fFunData);

    // The variables of the arguments used in place are the caller's, also those of its blocks
    // ("for (int i..." and "t[i].f(x)"):

    for (lFormal = funSymb->details.fun.params, lActual = fActuals; lFormal;
         lFormal = lFormal->next, lActual = lActual->bin.right) {
        if (lUsedInPlace(lFormal, lActual->bin.left))
            PostApplyToExpressions(lKeepVariable, body, lActual->bin.left, 0);
    }

    //<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<
    //<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<
    //<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<
    // !!! BEGIN !!! Temporary patch for "texobj" parameters!!! Don't assign!!!
    #define TYPE_BASE_TEXOBJ_FP30   (TYPE_BASE_FIRST_USER + 2)
    lFormal = funSymb->details.fun.params;
    lActual = fActuals;
    while (lFormal) {
        if (GetBase(lFormal->type) == TYPE_BASE_TEXOBJ_FP30) {
            assert(lActual->bin.left->common.kind == SYMB_N);
            lFormal->tempptr = (void *) lActual->bin.left->sym.symbol;
            lSetMark(lFormal, ALREADY_DUPLICATED);
        }
        lFormal = lFormal->next;
        lActual = lActual->bin.right;
    }
    // !!! END !!! Temporary patch for "texobj" parameters!!! Don't assign!!!
    //>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
    //>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
    //>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
    PostApplyToExpressions(ConvertLocalReferences, body, fFunData, 0);

    // Assign actual parameter expressions to parameters:

    newStmts.first = newStmts.last = NULL;
    lFormal = funSymb->details.fun.params;
    lActual = fActuals;
    while (lFormal) {
        assert(lActual->common.kind == BINARY_N);
        assert(lActual->bin.op == FUN_ARG_OP);
        if (((GetQualifiers(lFormal->type) & TYPE_QUALIFIER_IN) ||
             !(GetQualifiers(lFormal->type) & TYPE_QUALIFIER_OUT)) &&
            !lUsedInPlace(lFormal, lActual->bin.left) &&
            //<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<
            //<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<
            //<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<
            // !!! BEGIN !!! Temporary patch for "texobj" parameters!!! Don't assign!!!
             (GetBase(lFormal->type) != TYPE_BASE_TEXOBJ_FP30) &&
            // !!! Temporary patch for "texobj" parameters!!! Don't assign!!!
            //>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
            //>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
            //>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
             1)
        {
            lExpr = (expr *) NewSymbNode(VARIABLE_OP, lFormal);
            lExpr = ConvertLocalReferences(lExpr, fFunData, 0);
            nStmt = NewSimpleAssignmentStmt(Cg->pLastSourceLoc, lExpr, lActual->bin.left, 1);
            AppendStatements(&newStmts, nStmt);
        }
        lFormal = lFormal->next;
        lActual = lActual->bin.right;
    }
    AppendStatements(&newStmts, body);

    // Build assignment statements to copy "out" param's final values to actual parameters:

    lFormal = funSymb->details.fun.params;
    lActual = fActuals;
    while (lFormal) {
        if (GetQualifiers(lFormal->type) & TYPE_QUALIFIER_OUT) {
            lExpr = (expr *) NewSymbNode(VARIABLE_OP, lFormal);
            lExpr = ConvertLocalReferences(lExpr, fFunData, 0);
            nStmt = NewSimpleAssignmentStmt(Cg->pLastSourceLoc, lActual->bin.left, lExpr, 0);
            AppendStatements(&newStmts, nStmt);
        }
        lFormal = lFormal->next;
        lActual = lActual->bin.right;
    }

    // The next call's arrays may have other sizes (lGiveSize):

    lParam = funSymb->type->fun.paramtypes;
    for (lFormal = funSymb->details.fun.params; lFormal && lParam; lFormal = lFormal->next, lParam = lParam->next) {
        if (IsUnsizedArray(lParam->type))
            lFormal->type = lParam->type;
    }

    // Recursively expands calls in newly inlined finction:

    body = ExpandInlineFunctionCalls(funSymb->details.fun.locals, newStmts.first, fFunData);

    // Do some more stuff here...

    // Append the new statements:

    AppendStatements(&fFunData->statements, body);

} // ExpandInlineFunction

/*
 * ExpandInlineFunctionCallsNode() - Expand inline function calls in an expression.
 *
 */

static expr *ExpandInlineFunctionCallsNode(expr *fExpr, void *arg1, int arg2)
{
#define TEMP_ROOT      "$temp"

    InlineFunData *lFunData = (InlineFunData *) arg1;
    Symbol *lSymb, *retSymb;
    expr *lExpr;
    Type *funType, *retType;
    int vname;

    switch (fExpr->common.kind) {
    case DECL_N:
    case SYMB_N:
    case CONST_N:
    case UNARY_N:
        break;
    case BINARY_N:
        if (fExpr->bin.op == FUN_CALL_OP) {
            lExpr = fExpr->bin.left;
            if (lExpr->common.kind == SYMB_N) {
                lSymb = lExpr->sym.symbol;
                assert(IsFunction(lSymb));
                if (IsInline(lSymb)) {
                    funType = lSymb->type;
                    retType = funType->fun.rettype;
                    if (!IsVoid(retType)) {
                        vname = GetNumberedAtom(TEMP_ROOT, (*lFunData->nextTempIndex)++, 4, '\0');
                        retSymb = DefineVar(&lSymb->loc, lFunData->masterScope, vname, retType);
                        retSymb->flags = IN_MASTER_SCOPE;
                    } else {
                        retSymb = NULL;
                    }
                    if (Cg->options.Comments) {
                        AddComment(lFunData, Cg->pLastSourceLoc, "Begin inline function");
                        AddComment(lFunData, Cg->pLastSourceLoc, GetAtomString(atable, lSymb->name));
                    }
                    ExpandInlineFunction(lFunData, lSymb, retSymb, fExpr->bin.right);
                    if (Cg->options.Comments) {
                        AddComment(lFunData, Cg->pLastSourceLoc, "End inline function");
                        AddComment(lFunData, Cg->pLastSourceLoc, GetAtomString(atable, lSymb->name));
                    }
                    if (retSymb) {
                        fExpr = (expr *) NewSymbNode(VARIABLE_OP, retSymb);
                    } else {
                        fExpr = NULL; // function returning void
                    }
                } else {
                    // Not done yet:  Must continue to traverse call tree to find other
                    // functions that are called and inline their calls as needed.
                    // Or some such stuff...
                }
            }
        }
    case TRINARY_N:
        break;
    default:
        assert(!"bad kind to ExpandInlineFunctionCallsNode()");
        break;
    }
    return fExpr;
} // ExpandInlineFunctionCallsNode

/*
 * A call of a standard library function named name.
 */

static int IsStdlibCall(expr *fExpr, const char *name)
{
    Symbol *lSymb;

    if (!fExpr || fExpr->common.kind != BINARY_N || fExpr->bin.op != FUN_CALL_OP ||
        fExpr->bin.left->common.kind != SYMB_N)
        return 0;
    lSymb = fExpr->bin.left->sym.symbol;
    return lSymb->name == LookUpAddString(atable, name) &&
           lSymb->loc.file == LookUpAddString(atable, "<stdlib>");
} // IsStdlibCall

/*
 * RewriteTransposedMul() - "mul(transpose(M), v)" is "mul(v, M)" and "mul(v, transpose(M))" is
 *         "mul(M, v)": the matrix read as it is (MUL/MAD of its rows or DP4s with them, not a
 *         transposed copy built from its components). Vectors only: the standard library has
 *         the overload with the operands swapped for each of them.
 */

/*
 * A local matrix assigned "T = transpose(M)" once, with M a variable the program never writes,
 * used only as the matrix of "mul(T, v)" or "mul(v, T)": those read M as the transposed mul does
 * ("float4x4 T = transpose(M); oT = mul(T, p) + mul(T, q)"), and T is left unused. Also a matrix
 * transposed in place, "M = transpose(M)" (a uniform, in the samples' vertex lighting), where
 * that is the program's first mention of M, outside any loop or if: the assignment goes, and the
 * muls after it read M as it was.
 *
 * The same for a product, "T = mul(M, M2)" with M and M2 variables the program never writes:
 * each "mul(T, v)" becomes "mul(M, mul(M2, v))" (ReassociateMul), as long as that is shorter
 * than building the product: up to MAX_PRODUCT_USES uses, none in a loop.
 */

#define MAX_TRANSPOSED 8
#define MAX_SWAPS 32
#define MAX_PRODUCT_USES 3

typedef struct TransposedVars_Rec {
    int n;
    Symbol *t[MAX_TRANSPOSED], *m[MAX_TRANSPOSED];
    Symbol *m2[MAX_TRANSPOSED];     // a product's second matrix; NULL: a transpose
    expr *assign[MAX_TRANSPOSED];
    int bad[MAX_TRANSPOSED];
    int uses[MAX_TRANSPOSED];       // a product's uses as the matrix of a mul
    int seen[MAX_TRANSPOSED];       // CheckTransposedUses has passed the assignment
    int mentions[MAX_TRANSPOSED];   // M in place: its reads after the assignment (all in muls)
    int swaps[MAX_TRANSPOSED];      // M in place: the muls TransposedSwap turned
    struct { expr *call; Symbol *fun; expr *a, *b; int i; } swapped[MAX_SWAPS];
    int nswapped;                   // (to turn back where not all were)
    int inLoop;                     // CheckTransposedUses is in a loop
} TransposedVars;

// The candidate whose T (matrix 0) or whose M or M2 (matrix 1) is fSymb.
static int TransposedIndex(TransposedVars *tv, Symbol *fSymb, int matrix)
{
    int i;

    for (i = 0; tv && i < tv->n; i++) {
        if (matrix ? tv->m[i] == fSymb || tv->m2[i] == fSymb : tv->t[i] == fSymb)
            return i;
    }
    return -1;
} // TransposedIndex

// The candidate T is ruled out or a write of fSymb rules out the candidates that read it.
static void TransposedWritten(TransposedVars *tv, Symbol *fSymb)
{
    int i;

    for (i = 0; fSymb && i < tv->n; i++) {
        if (tv->m[i] == fSymb || tv->m2[i] == fSymb)
            tv->bad[i] = 1;
    }
} // TransposedWritten

// fExpr is a plain variable.
static int IsVariableNode(expr *fExpr)
{
    return fExpr && fExpr->common.kind == SYMB_N && fExpr->sym.op == VARIABLE_OP;
} // IsVariableNode

static int IsAssignOp(expr *fExpr)
{
    if (fExpr->common.kind == BINARY_N) {
        switch (fExpr->bin.op) {
        case ASSIGN_OP: case ASSIGN_V_OP: case ASSIGN_GEN_OP: case ASSIGN_MASKED_KV_OP:
        case ASSIGNMINUS_OP: case ASSIGNMOD_OP: case ASSIGNPLUS_OP: case ASSIGNSLASH_OP:
        case ASSIGNSTAR_OP:
            return 1;
        default:
            return 0;
        }
    }
    if (fExpr->common.kind == TRINARY_N) {
        switch (fExpr->tri.op) {
        case ASSIGN_COND_OP: case ASSIGN_COND_V_OP: case ASSIGN_COND_SV_OP: case ASSIGN_COND_GEN_OP:
            return 1;
        default:
            return 0;
        }
    }
    return 0;
} // IsAssignOp

// The variable an lvalue writes ("m[1].x" writes m).
static Symbol *LvalueBase(expr *fExpr)
{
    while (fExpr) {
        switch (fExpr->common.kind) {
        case SYMB_N:
            return fExpr->sym.op == VARIABLE_OP ? fExpr->sym.symbol : NULL;
        case UNARY_N:
            fExpr = fExpr->un.arg;
            break;
        case BINARY_N:
            fExpr = fExpr->bin.left;
            break;
        default:
            return NULL;
        }
    }
    return NULL;
} // LvalueBase

static int IsStdlibCall(expr *fExpr, const char *name);

// Candidates: a top-level "T = transpose(M)" or "T = mul(M, M2)" with T, M and M2 plain matrix
// variables.
static expr *FindTransposedVars(expr *fExpr, void *arg1, int arg2)
{
    TransposedVars *tv = (TransposedVars *) arg1;
    expr *r, *l;
    int i, product;

    if (!fExpr || fExpr->common.kind != BINARY_N || (fExpr->bin.op != ASSIGN_OP && fExpr->bin.op != ASSIGN_GEN_OP) ||
        !IsVariableNode(fExpr->bin.left) || !IsMatrix(fExpr->bin.left->common.type, NULL, NULL))
        return fExpr;
    r = fExpr->bin.right;
    l = r && r->common.kind == BINARY_N ? r->bin.right : NULL;
    product = IsStdlibCall(r, "mul");
    if ((!product && !IsStdlibCall(r, "transpose")) || !l || !IsVariableNode(l->bin.left) ||
        (product ? !l->bin.right || l->bin.right->bin.right || !IsVariableNode(l->bin.right->bin.left) ||
                   !IsMatrix(l->bin.left->common.type, NULL, NULL) ||
                   !IsMatrix(l->bin.right->bin.left->common.type, NULL, NULL)
                 : l->bin.right != NULL))
        return fExpr;
    if ((i = TransposedIndex(tv, fExpr->bin.left->sym.symbol, 0)) >= 0) {
        tv->bad[i] = 1;     // assigned twice
        return fExpr;
    }
    if (tv->n == MAX_TRANSPOSED)
        return fExpr;
    tv->t[tv->n] = fExpr->bin.left->sym.symbol;
    tv->m[tv->n] = l->bin.left->sym.symbol;
    tv->m2[tv->n] = product ? l->bin.right->bin.left->sym.symbol : NULL;
    tv->assign[tv->n] = fExpr;
    tv->uses[tv->n] = 0;
    tv->seen[tv->n] = 0;
    tv->mentions[tv->n] = 0;
    tv->swaps[tv->n] = 0;
    tv->bad[tv->n++] = 0;
    return fExpr;
} // FindTransposedVars

static void CheckTransposedUses(expr *fExpr, TransposedVars *tv);

// A matrix of a mul with a vector: a candidate T, or (not in a loop) a product of matrices that
// ReassociateMul turns into muls with vectors, "mul(mul(T, T2), v)".
static void CheckTransposedMatrix(expr *fExpr, TransposedVars *tv)
{
    expr *l = fExpr->bin.right;
    int i;

    if (IsVariableNode(fExpr) && (i = TransposedIndex(tv, fExpr->sym.symbol, 0)) >= 0) {
        if (tv->t[i] == tv->m[i] && !tv->seen[i])
            tv->bad[i] = 1;         // M in place, read before it is transposed
        tv->uses[i] += tv->inLoop ? MAX_PRODUCT_USES + 1 : 1;
        tv->mentions[i]++;
        return;
    }
    if (!tv->inLoop && IsStdlibCall(fExpr, "mul") && l && l->bin.right && !l->bin.right->bin.right &&
        IsMatrix(l->bin.left->common.type, NULL, NULL) && IsMatrix(l->bin.right->bin.left->common.type, NULL, NULL)) {
        CheckTransposedMatrix(l->bin.left, tv);
        CheckTransposedMatrix(l->bin.right->bin.left, tv);
        return;
    }
    CheckTransposedUses(fExpr, tv);
} // CheckTransposedMatrix

// Every use of a candidate T other than its assignment and the matrix of a mul with a vector,
// and every write of its M or M2 (or one passed to a function that is not the library's), rules
// it out.
static void CheckTransposedUses(expr *fExpr, TransposedVars *tv)
{
    expr *l, *a;
    int i, k;

    if (!fExpr)
        return;
    switch (fExpr->common.kind) {
    case SYMB_N:
        if (fExpr->sym.op == VARIABLE_OP && (i = TransposedIndex(tv, fExpr->sym.symbol, 0)) >= 0)
            tv->bad[i] = 1;
        return;
    case UNARY_N:
        CheckTransposedUses(fExpr->un.arg, tv);
        return;
    case BINARY_N:
        for (i = 0; i < tv->n; i++) {
            if (fExpr == tv->assign[i]) {   // its M is read here, not written
                tv->seen[i] = 1;
                if (tv->t[i] != tv->m[i])   // (in place: M is T)
                    CheckTransposedUses(fExpr->bin.right, tv);
                return;
            }
        }
        if (IsAssignOp(fExpr))
            TransposedWritten(tv, LvalueBase(fExpr->bin.left));
        if (fExpr->bin.op == FUN_CALL_OP) {
            l = fExpr->bin.right;
            if (IsStdlibCall(fExpr, "mul") && l && l->bin.right && !l->bin.right->bin.right) {
                for (k = 0; k < 2; k++) {
                    a = k == 0 ? l->bin.left : l->bin.right->bin.left;
                    if (IsMatrix(a->common.type, NULL, NULL) &&
                        IsVector((k == 0 ? l->bin.right->bin.left : l->bin.left)->common.type, NULL)) {
                        CheckTransposedMatrix(a, tv);
                        CheckTransposedUses(k == 0 ? l->bin.right->bin.left : l->bin.left, tv);
                        return;
                    }
                }
            }
            if (fExpr->bin.left->common.kind != SYMB_N ||
                fExpr->bin.left->sym.symbol->loc.file != LookUpAddString(atable, "<stdlib>")) {
                for (; l; l = l->bin.right)     // an out parameter may write it
                    TransposedWritten(tv, LvalueBase(l->bin.left));
            }
            CheckTransposedUses(fExpr->bin.right, tv);
            return;
        }
        CheckTransposedUses(fExpr->bin.left, tv);
        CheckTransposedUses(fExpr->bin.right, tv);
        return;
    case TRINARY_N:
        if (IsAssignOp(fExpr))
            TransposedWritten(tv, LvalueBase(fExpr->tri.arg1));
        CheckTransposedUses(fExpr->tri.arg1, tv);
        CheckTransposedUses(fExpr->tri.arg2, tv);
        CheckTransposedUses(fExpr->tri.arg3, tv);
        return;
    default:
        return;
    }
} // CheckTransposedUses

// fun on every statement, with tv->inLoop set for those in a loop (run more than once): a loop's
// condition, body and step, not a for loop's init.
static void ApplyToMulStatements(void (*fun)(stmt *, TransposedVars *), stmt *fStmt, TransposedVars *tv)
{
    int lInLoop;

    for (; fStmt; fStmt = fStmt->exprst.next) {
        lInLoop = tv->inLoop;
        switch (fStmt->exprst.kind) {
        case FOR_STMT:
            ApplyToMulStatements(fun, fStmt->forst.init, tv);
            tv->inLoop = 1;
            fun(fStmt, tv);
            ApplyToMulStatements(fun, fStmt->forst.body, tv);
            ApplyToMulStatements(fun, fStmt->forst.step, tv);
            break;
        case WHILE_STMT:
        case DO_STMT:
            tv->inLoop = 1;
            fun(fStmt, tv);
            ApplyToMulStatements(fun, fStmt->whilest.body, tv);
            break;
        case IF_STMT:
            fun(fStmt, tv);
            ApplyToMulStatements(fun, fStmt->ifst.thenstmt, tv);
            ApplyToMulStatements(fun, fStmt->ifst.elsestmt, tv);
            break;
        case BLOCK_STMT:
            ApplyToMulStatements(fun, fStmt->blockst.body, tv);
            break;
        default:
            fun(fStmt, tv);
            break;
        }
        tv->inLoop = lInLoop;
    }
} // ApplyToMulStatements

// CheckTransposedUses on a statement's own expression.
static void CheckTransposedUsesStmt(stmt *fStmt, TransposedVars *tv)
{
    switch (fStmt->exprst.kind) {
    case EXPR_STMT:
        CheckTransposedUses(fStmt->exprst.exp, tv);
        break;
    case IF_STMT:
        CheckTransposedUses(fStmt->ifst.cond, tv);
        break;
    case WHILE_STMT:
    case DO_STMT:
        CheckTransposedUses(fStmt->whilest.cond, tv);
        break;
    case FOR_STMT:
        CheckTransposedUses(fStmt->forst.cond, tv);
        break;
    case RETURN_STMT:
        CheckTransposedUses(fStmt->returnst.exp, tv);
        break;
    case DISCARD_STMT:
        CheckTransposedUses(fStmt->discardst.cond, tv);
        break;
    default:
        break;
    }
} // CheckTransposedUsesStmt

// A product candidate stands for its mul.
static int IsProductVar(TransposedVars *tv, expr *fExpr)
{
    int i;

    return IsVariableNode(fExpr) && (i = TransposedIndex(tv, fExpr->sym.symbol, 0)) >= 0 &&
           tv->m2[i] && !tv->bad[i] && tv->uses[i] <= MAX_PRODUCT_USES;
} // IsProductVar

// The library's mul for these operand types, exactly; NULL if there is none.
static Symbol *FindMul(Symbol *fMul, Type *fA, Type *fB)
{
    Symbol *lSymb;
    TypeList *p;

    for (lSymb = LookUpSymbol(CurrentScope, fMul->name); lSymb; lSymb = lSymb->details.fun.overload) {
        p = lSymb->type->fun.paramtypes;
        if (p && p->next && !p->next->next && IsSameUnqualifiedType(p->type, fA) &&
            IsSameUnqualifiedType(p->next->type, fB))
            return lSymb;
    }
    return NULL;
} // FindMul

// A new call "mul(a, b)"; NULL if the library has no mul for exactly these operand types.
static expr *NewMulCall(Symbol *fMul, expr *a, expr *b)
{
    Symbol *lSymb = FindMul(fMul, a->common.type, b->common.type);
    expr *lFun;

    if (!lSymb)
        return NULL;
    lFun = (expr *) NewSymbNode(VARIABLE_OP, lSymb);
    return NewFunctionCallOperator(Cg->tokenLoc, lFun, ArgumentList(Cg->tokenLoc, ArgumentList(Cg->tokenLoc, NULL, a), b));
} // NewMulCall

/*
 * ReassociateMul() - "mul(mul(A, B), v)" is "mul(A, mul(B, v))" and "mul(v, mul(A, B))" is
 *         "mul(mul(v, A), B)": two matrix-vector products in place of building the matrix product
 *         (16 MUL/MAD for 4x4 matrices) and multiplying the vector by it. The product may also be
 *         a candidate T above. Applied again until no product is left, so that longer chains
 *         become a product per matrix. Not in a loop: unrolled, the loop would multiply by the
 *         matrices in every iteration, where the product is built once (the same expression).
 */

static expr *TransposedSwap(expr *fExpr, TransposedVars *tv);

static expr *ReassociateMul(expr *fExpr, TransposedVars *tv)
{
    expr *a, *b, *m, *v, *lList, *lInner, *lOuter, *ma, *mb;
    Symbol *lMul;
    int k, i;

    while (!tv->inLoop && IsStdlibCall(fExpr, "mul")) {
        lMul = fExpr->bin.left->sym.symbol;
        lList = fExpr->bin.right;
        if (!lList || !lList->bin.right || lList->bin.right->bin.right)
            return fExpr;
        a = lList->bin.left;
        b = lList->bin.right->bin.left;
        lOuter = NULL;
        for (k = 0; k < 2 && !lOuter; k++) {
            m = k == 0 ? a : b;
            v = k == 0 ? b : a;
            if (!IsVector(v->common.type, NULL))
                continue;
            if (IsProductVar(tv, m)) {
                i = TransposedIndex(tv, m->sym.symbol, 0);
                ma = (expr *) NewSymbNode(VARIABLE_OP, tv->m[i]);
                mb = (expr *) NewSymbNode(VARIABLE_OP, tv->m2[i]);
            } else if (IsStdlibCall(m, "mul") && m->bin.right && m->bin.right->bin.right &&
                       !m->bin.right->bin.right->bin.right && IsMatrix(m->common.type, NULL, NULL)) {
                ma = m->bin.right->bin.left;
                mb = m->bin.right->bin.right->bin.left;
                if (!IsMatrix(ma->common.type, NULL, NULL) || !IsMatrix(mb->common.type, NULL, NULL))
                    continue;
            } else {
                continue;
            }
            if (k == 0) {
                lInner = NewMulCall(lMul, mb, v);
                lOuter = lInner ? NewMulCall(lMul, ma, lInner) : NULL;
            } else {
                lInner = NewMulCall(lMul, v, ma);
                lOuter = lInner ? NewMulCall(lMul, lInner, mb) : NULL;
            }
            if (lOuter && !IsSameUnqualifiedType(lOuter->common.type, fExpr->common.type))
                lOuter = NULL;
            if (lOuter) {
                // the vector's side may again be a product: "mul(A, mul(mul(B, C), v))"
                lList = lOuter->bin.right;
                if (k == 0)
                    lList->bin.right->bin.left = lInner = ReassociateMul(lInner, tv);
                else
                    lList->bin.left = lInner = ReassociateMul(lInner, tv);
                // its matrices may be transposed ones: "mul(T, mul(T2, v))" (operands swapped
                // only now)
                TransposedSwap(lInner, tv);
                TransposedSwap(lOuter, tv);
            }
        }
        if (!lOuter)
            return fExpr;
        fExpr = lOuter;
    }
    return fExpr;
} // ReassociateMul

static expr *TransposedSwap(expr *fExpr, TransposedVars *tv)
{
    expr *a, *b, *m, *v, *lList;
    Symbol *lSymb;
    TypeList *p;
    int k, i;

    if (!IsStdlibCall(fExpr, "mul"))
        return fExpr;
    lList = fExpr->bin.right;
    if (!lList || !lList->bin.right || lList->bin.right->bin.right)
        return fExpr;
    a = lList->bin.left;
    b = lList->bin.right->bin.left;
    for (k = 0; k < 2; k++) {
        m = k == 0 ? a : b;
        v = k == 0 ? b : a;
        if (!IsVector(v->common.type, NULL))
            continue;
        i = -1;
        if (IsVariableNode(m) && (i = TransposedIndex(tv, m->sym.symbol, 0)) >= 0 && !tv->bad[i] &&
            !tv->m2[i]) {
            m = (expr *) NewSymbNode(VARIABLE_OP, tv->m[i]);    // T stands for transpose(M)
            m->common.type = tv->assign[i]->bin.right->bin.right->bin.left->common.type;
        } else if (IsStdlibCall(m, "transpose") && m->bin.right && !m->bin.right->bin.right) {
            m = m->bin.right->bin.left;
            i = -1;
        } else {
            continue;
        }
        // the overload taking (v, M) for k == 0, (M, v) for k == 1
        for (lSymb = LookUpSymbol(CurrentScope, fExpr->bin.left->sym.symbol->name); lSymb;
             lSymb = lSymb->details.fun.overload) {
            p = lSymb->type->fun.paramtypes;
            if (p && p->next && !p->next->next &&
                IsSameUnqualifiedType(p->type, (k == 0 ? v : m)->common.type) &&
                IsSameUnqualifiedType(p->next->type, (k == 0 ? m : v)->common.type) &&
                IsSameUnqualifiedType(lSymb->type->fun.rettype, fExpr->common.type))
                break;
        }
        if (!lSymb)
            continue;
        if (i >= 0 && tv->t[i] == tv->m[i]) {
            if (tv->nswapped == MAX_SWAPS) {
                tv->bad[i] = 1;     // (not all kept for turning back: none made)
                continue;
            }
            tv->swapped[tv->nswapped].call = fExpr;
            tv->swapped[tv->nswapped].fun = fExpr->bin.left->sym.symbol;
            tv->swapped[tv->nswapped].a = a;
            tv->swapped[tv->nswapped].b = b;
            tv->swapped[tv->nswapped++].i = i;
            tv->swaps[i]++;
        }
        fExpr->bin.left->sym.symbol = lSymb;
        lList->bin.left = k == 0 ? v : m;
        lList->bin.right->bin.left = k == 0 ? m : v;
        break;
    }
    return fExpr;
} // TransposedSwap

static expr *RewriteTransposedMul(expr *fExpr, void *arg1, int arg2)
{
    TransposedVars *tv = (TransposedVars *) arg1;

    return ReassociateMul(TransposedSwap(fExpr, tv), tv);
} // RewriteTransposedMul

static void RewriteTransposedMulStmt(stmt *fStmt, TransposedVars *tv)
{
    PostApplyToExpressionsLocal(RewriteTransposedMul, fStmt, tv, 0);
} // RewriteTransposedMulStmt

/*
 * ExpandInlineFunctionCallsStmt() - Expand inline function calls in a statement.
 *
 */

static stmt *ExpandInlineFunctionCallsStmt(stmt *fStmt, void *arg1, int arg2)
{
    InlineFunData *lFunData = (InlineFunData *) arg1;

    lFunData->statements.first = NULL;
    lFunData->statements.last = NULL;
    PostApplyToExpressionsLocal(ExpandInlineFunctionCallsNode, fStmt, arg1, arg2);
    if (lFunData->statements.first) {
        lFunData->statements.last->commonst.next = fStmt;
        fStmt = lFunData->statements.first;
    }
    lFunData->statements.first = NULL;
    lFunData->statements.last = NULL;
    return fStmt;
} // ExpandInlineFunctionCallsStmt

/*
 * OrderSideEffectsStmt() - An expression's operands are evaluated left to right, all of them, those
 * of "?:", "&&" and "||" too, as the reference compiler does. Calls are inlined before their
 * statement, so what changes a variable gets a statement of its own first, in order, and a value
 * read before it a temporary:
 *
 *   r = x++ > 1 ? x * h(x) : y      (h's parameter inout)
 *     t1 = x, ++x, t2 = x, t3 = h(x), r = t1 > 1 ? t2 * t3 : y
 */

static int lIsAssignment(expr *fExpr)
{
    if (fExpr->common.kind != BINARY_N)
        return 0;
    switch (fExpr->bin.op) {
    case ASSIGN_OP: case ASSIGN_V_OP: case ASSIGN_GEN_OP: case ASSIGNMINUS_OP: case ASSIGNMOD_OP:
    case ASSIGNPLUS_OP: case ASSIGNSLASH_OP: case ASSIGNSTAR_OP:
        return 1;
    }
    return 0;
} // lIsAssignment

static int lIsIncDec(expr *fExpr)
{
    return fExpr->common.kind == UNARY_N && (fExpr->un.op == PREINC_OP || fExpr->un.op == PREDEC_OP ||
                                             fExpr->un.op == POSTINC_OP || fExpr->un.op == POSTDEC_OP);
} // lIsIncDec

static int lIsCall(expr *fExpr)
{
    return fExpr->common.kind == BINARY_N && fExpr->bin.op == FUN_CALL_OP;
} // lIsCall

// Does the call write the argument of this type, its nth ("this" is written like an out one)?
static int lWritesArgument(expr *fCall, TypeList *fFormal, int n)
{
    return (fFormal && (GetQualifiers(fFormal->type) & TYPE_QUALIFIER_OUT)) ||
           (n == 0 && fCall->bin.left->common.kind == SYMB_N &&
            (fCall->bin.left->sym.symbol->properties & SYMB_IS_METHOD));
} // lWritesArgument

static Symbol *lBaseVariable(expr *fExpr)
{
    while (fExpr) {
        if (fExpr->common.kind == SYMB_N)
            return fExpr->sym.op == VARIABLE_OP ? fExpr->sym.symbol : NULL;
        if (fExpr->common.kind == UNARY_N)
            fExpr = fExpr->un.arg;
        else if (fExpr->common.kind == BINARY_N)
            fExpr = fExpr->bin.left;
        else
            break;
    }
    return NULL;
} // lBaseVariable

/*
 * lWrites() - Does evaluating fExpr write the variable (any, if NULL)?
 */

static int lWrites(expr *fExpr, Symbol *var)
{
    TypeList *lFormal;
    expr *lArg;
    int n;

    if (!fExpr)
        return 0;
    switch (fExpr->common.kind) {
    case UNARY_N:
        if (lIsIncDec(fExpr) && (!var || lBaseVariable(fExpr->un.arg) == var))
            return 1;
        return lWrites(fExpr->un.arg, var);
    case BINARY_N:
        if (lIsAssignment(fExpr) && (!var || lBaseVariable(fExpr->bin.left) == var))
            return 1;
        if (lIsCall(fExpr)) {
            lFormal = fExpr->bin.left->common.type->fun.paramtypes;
            for (n = 0, lArg = fExpr->bin.right; lArg; lArg = lArg->bin.right, n++) {
                if (lWritesArgument(fExpr, lFormal, n) && (!var || lBaseVariable(lArg->bin.left) == var))
                    return 1;
                lFormal = lFormal ? lFormal->next : NULL;
            }
        }
        return lWrites(fExpr->bin.left, var) || lWrites(fExpr->bin.right, var);
    case TRINARY_N:
        return lWrites(fExpr->tri.arg1, var) || lWrites(fExpr->tri.arg2, var) ||
               lWrites(fExpr->tri.arg3, var);
    default:
        return 0;
    }
} // lWrites

// Does fExpr read a variable that evaluating later writes?
static int lReadsWritten(expr *fExpr, expr *later)
{
    if (!fExpr || !later)
        return 0;
    switch (fExpr->common.kind) {
    case SYMB_N:
        return fExpr->sym.op == VARIABLE_OP && lWrites(later, fExpr->sym.symbol);
    case UNARY_N:
        return lReadsWritten(fExpr->un.arg, later);
    case BINARY_N:
        return lReadsWritten(fExpr->bin.left, later) || lReadsWritten(fExpr->bin.right, later);
    case TRINARY_N:
        return lReadsWritten(fExpr->tri.arg1, later) || lReadsWritten(fExpr->tri.arg2, later) ||
               lReadsWritten(fExpr->tri.arg3, later);
    default:
        return 0;
    }
} // lReadsWritten

static void lAppendExpr(StmtList *fList, expr *fExpr)
{
    AppendStatements(fList, (stmt *) NewExprStmt(Cg->pLastSourceLoc, fExpr));
} // lAppendExpr

static expr *lInTemp(expr *fExpr, StmtList *fList)
{
    expr *tmp = (expr *) NewTmp(fExpr);

    lAppendExpr(fList, NewSimpleAssignment(Cg->pLastSourceLoc, tmp, fExpr, 1));
    return DupNode(tmp);
} // lInTemp

static expr *lOrder(expr *fExpr, StmtList *fList, int IsValue);

// An operand's value, still the same after the operands later (two at most)
static expr *lOrderOperand(expr *fExpr, expr *later, expr *later2, StmtList *fList)
{
    if (!fExpr)
        return fExpr;
    fExpr = lOrder(fExpr, fList, 1);
    if (lReadsWritten(fExpr, later) || lReadsWritten(fExpr, later2))
        fExpr = lInTemp(fExpr, fList);
    return fExpr;
} // lOrderOperand

// Something assigned: its indices are values, it is not
static expr *lOrderLvalue(expr *fExpr, expr *later, StmtList *fList)
{
    if (fExpr->common.kind == UNARY_N) {
        fExpr->un.arg = lOrderLvalue(fExpr->un.arg, later, fList);
    } else if (fExpr->common.kind == BINARY_N) {
        fExpr->bin.left = lOrderLvalue(fExpr->bin.left, later, fList);
        if (fExpr->bin.op == ARRAY_INDEX_OP)
            fExpr->bin.right = lOrderOperand(fExpr->bin.right, later, NULL, fList);
    }
    return fExpr;
} // lOrderLvalue

static void lOrderArguments(expr *fCall, StmtList *fList)
{
    TypeList *lFormal = fCall->bin.left->common.type->fun.paramtypes;
    expr *lArg;
    int n;

    for (n = 0, lArg = fCall->bin.right; lArg; lArg = lArg->bin.right, n++) {
        if (lWritesArgument(fCall, lFormal, n) && lArg->bin.left->common.IsLValue)
            lArg->bin.left = lOrderLvalue(lArg->bin.left, lArg->bin.right, fList);
        else
            lArg->bin.left = lOrderOperand(lArg->bin.left, lArg->bin.right, NULL, fList);
        lFormal = lFormal ? lFormal->next : NULL;
    }
} // lOrderArguments

static int lWritesOwnArguments(expr *fCall)
{
    TypeList *lFormal = fCall->bin.left->common.type->fun.paramtypes;
    expr *lArg;
    int n;

    for (n = 0, lArg = fCall->bin.right; lArg; lArg = lArg->bin.right, n++) {
        if (lWritesArgument(fCall, lFormal, n))
            return 1;
        lFormal = lFormal ? lFormal->next : NULL;
    }
    return 0;
} // lWritesOwnArguments

static int lHasWritingCall(expr *fExpr)
{
    if (!fExpr)
        return 0;
    switch (fExpr->common.kind) {
    case UNARY_N:
        return lHasWritingCall(fExpr->un.arg);
    case BINARY_N:
        return (lIsCall(fExpr) && lWritesOwnArguments(fExpr)) || lHasWritingCall(fExpr->bin.left) ||
               lHasWritingCall(fExpr->bin.right);
    case TRINARY_N:
        return lHasWritingCall(fExpr->tri.arg1) || lHasWritingCall(fExpr->tri.arg2) ||
               lHasWritingCall(fExpr->tri.arg3);
    default:
        return 0;
    }
} // lHasWritingCall

static expr *lOrder(expr *fExpr, StmtList *fList, int IsValue)
{
    expr *lExpr;

    if (!fExpr || (!lWrites(fExpr, NULL) && IsValue))
        return fExpr;
    switch (fExpr->common.kind) {
    case UNARY_N:
        if (!lIsIncDec(fExpr)) {
            fExpr->un.arg = lOrder(fExpr->un.arg, fList, IsValue);
            return fExpr->un.arg ? fExpr : NULL;
        }
        fExpr->un.arg = lOrderLvalue(fExpr->un.arg, NULL, fList);
        lExpr = DupExpr(fExpr->un.arg);
        if (IsValue && (fExpr->un.op == POSTINC_OP || fExpr->un.op == POSTDEC_OP))
            lExpr = lInTemp(lExpr, fList);
        if (fExpr->un.op == POSTINC_OP)
            fExpr->un.op = PREINC_OP;
        else if (fExpr->un.op == POSTDEC_OP)
            fExpr->un.op = PREDEC_OP;
        lAppendExpr(fList, fExpr);
        return IsValue ? lExpr : NULL;
    case BINARY_N:
        if (fExpr->bin.op == COMMA_OP) {
            if ((lExpr = lOrder(fExpr->bin.left, fList, 0)) != NULL)
                lAppendExpr(fList, lExpr);
            return lOrder(fExpr->bin.right, fList, IsValue);
        }
        if (lIsAssignment(fExpr)) {
            fExpr->bin.left = lOrderLvalue(fExpr->bin.left, fExpr->bin.right, fList);
            fExpr->bin.right = lOrder(fExpr->bin.right, fList, 1);
            lAppendExpr(fList, fExpr);
            return IsValue ? DupExpr(fExpr->bin.left) : NULL;
        }
        if (lIsCall(fExpr)) {
            lOrderArguments(fExpr, fList);
            if (!lWritesOwnArguments(fExpr))
                return fExpr;
            if (IsValue && !IsVoid(fExpr->common.type))
                return lInTemp(fExpr, fList);
            lAppendExpr(fList, fExpr);
            return NULL;
        }
        fExpr->bin.left = lOrderOperand(fExpr->bin.left, fExpr->bin.right, NULL, fList);
        fExpr->bin.right = lOrder(fExpr->bin.right, fList, 1);
        return fExpr;
    case TRINARY_N:
        fExpr->tri.arg1 = lOrderOperand(fExpr->tri.arg1, fExpr->tri.arg2, fExpr->tri.arg3, fList);
        // "c ? f(x) : x": x as it was before the call, as the reference compiler (and C) has it
        if (lHasWritingCall(fExpr->tri.arg2) && !lWrites(fExpr->tri.arg3, NULL) &&
            lReadsWritten(fExpr->tri.arg3, fExpr->tri.arg2))
            fExpr->tri.arg3 = lInTemp(fExpr->tri.arg3, fList);
        fExpr->tri.arg2 = lOrderOperand(fExpr->tri.arg2, fExpr->tri.arg3, NULL, fList);
        fExpr->tri.arg3 = lOrder(fExpr->tri.arg3, fList, 1);
        return fExpr;
    default:
        return fExpr;
    }
} // lOrder

static stmt *OrderSideEffectsStmt(stmt *fStmt, void *arg1, int arg2)
{
    StmtList lList;
    expr **pExpr = NULL, *lExpr;

    switch (fStmt->commonst.kind) {
    case EXPR_STMT:
        pExpr = &fStmt->exprst.exp;
        break;
    case IF_STMT:
        pExpr = &fStmt->ifst.cond;
        break;
    case RETURN_STMT:
        pExpr = &fStmt->returnst.exp;
        break;
    case DISCARD_STMT:
        pExpr = &fStmt->discardst.cond;
        break;
    default:            // (loops: conditions that change something are an if in the body, NewLoopStmt)
        return fStmt;
    }
    if (!(lExpr = *pExpr))
        return fStmt;
    lList.first = lList.last = NULL;
    if (fStmt->commonst.kind == EXPR_STMT) {
        // the statement's own assignment and call stay
        if (lIsAssignment(lExpr)) {
            if (!lWrites(lExpr->bin.left, NULL) && !lWrites(lExpr->bin.right, NULL))
                return fStmt;
            pExpr = &lExpr->bin.right;
            if (!lIsCall(*pExpr) || lReadsWritten(lExpr->bin.left, *pExpr))
                lExpr->bin.left = lOrderLvalue(lExpr->bin.left, *pExpr, &lList);
        }
        lExpr = *pExpr;
    }
    if (lIsIncDec(lExpr) && pExpr == &fStmt->exprst.exp) {
        lExpr->un.arg = lOrderLvalue(lExpr->un.arg, NULL, &lList);
    } else if (lIsCall(lExpr) && fStmt->commonst.kind == EXPR_STMT) {
        if (lWrites(lExpr->bin.right, NULL))
            lOrderArguments(lExpr, &lList);
    } else if (lWrites(lExpr, NULL)) {
        *pExpr = lOrder(lExpr, &lList, fStmt->commonst.kind != EXPR_STMT || pExpr != &fStmt->exprst.exp);
    }
    if (!lList.first)
        return fStmt;
    AppendStatements(&lList, fStmt);
    return lList.first;
} // OrderSideEffectsStmt

/*
 * ExpandInlineFunctionCalls() - Recursively walk a program'm call graph from main
 *         expanding function calls that have the attribute "inline".
 *
 * Assumes no recursion in inlined functions.
 *
 */

stmt *ExpandInlineFunctionCalls(Scope *fscope, stmt *body, InlineFunData *fFunData)
{
    static int funcount = 0, tempcount = 0;    // again after ResolveInterfaceCalls: new names
    InlineFunData lFunData;
    stmt *lStmt;

    if (fFunData) {
        lFunData.superGlobalScope = fFunData->superGlobalScope;
        lFunData.globalScope = fFunData->globalScope;
        lFunData.masterScope = fFunData->masterScope;
        lFunData.calleeScope = fscope;
        lFunData.nextFunInlineIndex = fFunData->nextFunInlineIndex;
        lFunData.nextTempIndex = fFunData->nextTempIndex;
        lFunData.funInlineIndex = fFunData->funInlineIndex;
    } else {
        lFunData.superGlobalScope = fscope->parent->parent;
        lFunData.globalScope = fscope->parent;
        lFunData.masterScope = fscope;
        lFunData.calleeScope = NULL;
        lFunData.nextFunInlineIndex = &funcount;
        lFunData.nextTempIndex = &tempcount;
        lFunData.funInlineIndex = 999;
        lCallNumber = 0;
    }
    lFunData.funIndex = 0;
    lFunData.statements.first = NULL;
    lFunData.statements.last = NULL;
    lFunData.scratch = NULL;
    body = PostApplyToStatements(OrderSideEffectsStmt, body, NULL, 0);

    {
        TransposedVars tv;
        int i, k;

        tv.n = 0;
        ApplyToTopExpressions(FindTransposedVars, body, &tv, 0);
        tv.inLoop = 0;
        if (tv.n)
            ApplyToMulStatements(CheckTransposedUsesStmt, body, &tv);
        tv.nswapped = 0;
        for (i = 0; i < tv.n; i++) {
            // M transposed in place: a statement of the body's own (not in a loop or an if)
            if (tv.t[i] != tv.m[i] || tv.m2[i] || tv.bad[i])
                continue;
            for (lStmt = body; lStmt && !(lStmt->exprst.kind == EXPR_STMT && lStmt->exprst.exp == tv.assign[i]);
                 lStmt = lStmt->exprst.next)
                ;
            if (!lStmt)
                tv.bad[i] = 1;
        }
        ApplyToMulStatements(RewriteTransposedMulStmt, body, &tv);
        for (i = 0; i < tv.n; i++) {
            // M in place: the assignment goes where every read became a mul reading M as it
            // was; else those muls are turned back (and read the transposed M)
            if (tv.t[i] != tv.m[i] || tv.m2[i] || tv.bad[i])
                continue;
            if (tv.swaps[i] == tv.mentions[i]) {
                for (lStmt = body; lStmt && lStmt->exprst.exp != tv.assign[i]; lStmt = lStmt->exprst.next)
                    ;
                lStmt->exprst.exp = tv.assign[i]->bin.left;
                continue;
            }
            for (k = 0; k < tv.nswapped; k++) {
                if (tv.swapped[k].i != i)
                    continue;
                tv.swapped[k].call->bin.left->sym.symbol = tv.swapped[k].fun;
                tv.swapped[k].call->bin.right->bin.left = tv.swapped[k].a;
                tv.swapped[k].call->bin.right->bin.right->bin.left = tv.swapped[k].b;
            }
        }
    }
    lStmt = PostApplyToStatements(ExpandInlineFunctionCallsStmt, body, &lFunData, 0);
    return lStmt;

} // ExpandInlineFunctionCalls

/*
 * Calls through interfaces. After inlining, an interface method is called on a struct (one
 * passed for an interface parameter is used in place: lUsedInPlace), or on a variable of the
 * interface (or a constant element of an array of them). A variable takes the struct of the last
 * assignment to it: "i = a" assigns a's value to a hidden variable of a's struct, "i$A", and a
 * call "i.f(x)" after it is "i$A.f(x)", A's own f. Where an if or a loop may have assigned
 * structs of two types, which one the variable holds is not known: an error, as the reference
 * compiler. The methods found are inlined in turn (and may call through interfaces again).
 * An element at a variable index ("s[i].f(x)" in a loop) waits for the loop to be unrolled
 * (compile.c), and is an error only after that (final).
 */

#define MAX_IFACE_BINDINGS 64
#define IFACE_AMBIGUOUS ((Type *) 1)

typedef struct IfaceBinding_Rec {
    Symbol *var;
    int index;          // the element of an array, or -1
    Type *type;         // the struct it holds, or IFACE_AMBIGUOUS
} IfaceBinding;

typedef struct IfaceTable_Rec {
    int n;
    IfaceBinding b[MAX_IFACE_BINDINGS];
} IfaceTable;

typedef struct IfaceData_Rec {
    Scope *masterScope;
    int final;
    int resolved;
    int deferred;       // elements at a variable index, before loops are unrolled
    int failed;
} IfaceData;

/* The hidden variables made so far: an assignment to one binds its interface variable again in
 * a later pass. */

typedef struct IfaceHidden_Rec {
    Symbol *hidden, *var;
    int index;
} IfaceHidden;

static IfaceHidden *lHidden;
static int lNumHidden, lMaxHidden;

/*
 * ResetInlineState() - Forget the hidden variables (in the pools of a compilation that ended).
 */

void ResetInlineState(void)
{
    lHidden = NULL;
    lNumHidden = lMaxHidden = 0;
} // ResetInlineState

static int lIsInterface(Type *fType)
{
    return fType && IsCategory(fType, TYPE_CATEGORY_STRUCT) && fType->str.unqualifiedtype &&
           fType->str.unqualifiedtype->str.IsInterface;
} // lIsInterface

static IfaceBinding *lFindBinding(IfaceTable *fTable, Symbol *var, int index)
{
    int ii;

    for (ii = 0; ii < fTable->n; ii++) {
        if (fTable->b[ii].var == var && fTable->b[ii].index == index)
            return &fTable->b[ii];
    }
    return NULL;
} // lFindBinding

static void lBind(IfaceTable *fTable, Symbol *var, int index, Type *fType)
{
    IfaceBinding *lBinding = lFindBinding(fTable, var, index);

    if (!lBinding && fTable->n < MAX_IFACE_BINDINGS) {
        lBinding = &fTable->b[fTable->n++];
        lBinding->var = var;
        lBinding->index = index;
    }
    if (lBinding)
        lBinding->type = fType;
} // lBind

/*
 * lMerge() - What a variable holds after an if or a loop: what both ways have it hold.
 */

static void lMerge(IfaceTable *fTable, IfaceTable *aTable, IfaceTable *bTable)
{
    IfaceBinding *lBinding;
    int ii;

    *fTable = *aTable;
    for (ii = 0; ii < bTable->n; ii++) {
        lBinding = lFindBinding(fTable, bTable->b[ii].var, bTable->b[ii].index);
        if (!lBinding) {
            lBind(fTable, bTable->b[ii].var, bTable->b[ii].index, bTable->b[ii].type);
        } else if (lBinding->type != bTable->b[ii].type) {
            lBinding->type = IFACE_AMBIGUOUS;
        }
    }
} // lMerge

/*
 * lInterfaceKey() - The variable and element an interface expression names, or 0.
 */

static int lInterfaceKey(expr *fExpr, Symbol **var, int *index)
{
    if (fExpr->common.kind == SYMB_N && fExpr->sym.op == VARIABLE_OP) {
        *var = fExpr->sym.symbol;
        *index = -1;
        return 1;
    }
    if (fExpr->common.kind == BINARY_N && fExpr->bin.op == ARRAY_INDEX_OP &&
        fExpr->bin.left->common.kind == SYMB_N && fExpr->bin.left->sym.op == VARIABLE_OP &&
        fExpr->bin.right->common.kind == CONST_N)
    {
        *var = fExpr->bin.left->sym.symbol;
        *index = fExpr->bin.right->co.val[0].i;
        return 1;
    }
    return 0;
} // lInterfaceKey

/*
 * lHiddenVariable() - The variable of struct fType that holds what an interface variable (or
 *         element) holds when it holds such a struct.
 */

static expr *lHiddenVariable(IfaceData *fData, Symbol *var, int index, Type *fType)
{
    char lName[256];
    int atom;
    Symbol *lSymb;

    if (index >= 0) {
        sprintf(lName, "%s$%d$%s", GetAtomString(atable, var->name), index,
                GetAtomString(atable, fType->str.tag));
    } else {
        sprintf(lName, "%s$%s", GetAtomString(atable, var->name),
                GetAtomString(atable, fType->str.tag));
    }
    atom = LookUpAddString(atable, lName);
    lSymb = LookUpLocalSymbol(fData->masterScope, atom);
    if (!lSymb) {
        lSymb = DefineVar(&var->loc, fData->masterScope, atom, fType);
        if (lNumHidden == lMaxHidden) {
            IfaceHidden *lMore;     // (memory.h makes realloc the pool's, without the old size)

            lMaxHidden = lMaxHidden ? lMaxHidden * 2 : 16;
            lMore = (IfaceHidden *) malloc(lMaxHidden * sizeof(IfaceHidden));
            if (lNumHidden)
                memcpy(lMore, lHidden, lNumHidden * sizeof(IfaceHidden));
            lHidden = lMore;
        }
        lHidden[lNumHidden].hidden = lSymb;
        lHidden[lNumHidden].var = var;
        lHidden[lNumHidden].index = index;
        lNumHidden++;
    }
    return (expr *) NewSymbNode(VARIABLE_OP, lSymb);
} // lHiddenVariable

/*
 * lStructHeld() - The struct an interface (or struct) expression holds, its expression made the
 *         hidden variable that holds it; NULL if not known.
 */

static Type *lStructHeld(IfaceData *fData, IfaceTable *fTable, expr **fExpr)
{
    IfaceBinding *lBinding;
    Symbol *var;
    int index;

    if (!lIsInterface((*fExpr)->common.type))
        return (*fExpr)->common.type->str.unqualifiedtype;
    if (!fData->final && (*fExpr)->common.kind == BINARY_N && (*fExpr)->bin.op == ARRAY_INDEX_OP &&
        (*fExpr)->bin.right->common.kind != CONST_N)
    {
        fData->deferred++;
        return NULL;
    }
    if (lInterfaceKey(*fExpr, &var, &index) &&
        (lBinding = lFindBinding(fTable, var, index)) != NULL && lBinding->type != IFACE_AMBIGUOUS)
    {
        *fExpr = lHiddenVariable(fData, var, index, lBinding->type);
        return lBinding->type;
    }
    if (!fData->failed)
        SemanticError(Cg->pLastSourceLoc, ERROR___INTERFACE_TYPE);
    fData->failed = 1;
    return NULL;
} // lStructHeld

static void lResolveExpr(expr *fExpr, IfaceTable *fTable, IfaceData *fData)
{
    Symbol *lSymb, *lMethod, *var;
    Type *lType;
    expr *lExpr;
    int index;

    if (!fExpr)
        return;
    switch (fExpr->common.kind) {
    case UNARY_N:
        lResolveExpr(fExpr->un.arg, fTable, fData);
        break;
    case BINARY_N:
        lResolveExpr(fExpr->bin.left, fTable, fData);
        lResolveExpr(fExpr->bin.right, fTable, fData);
        if (fExpr->bin.op == FUN_CALL_OP && fExpr->bin.left->common.kind == SYMB_N) {
            // a method of an interface: the method of the struct its object holds
            lSymb = fExpr->bin.left->sym.symbol;
            if (!(lSymb->properties & SYMB_IS_METHOD) ||
                !lIsInterface(lSymb->type->fun.paramtypes->type) || !fExpr->bin.right)
                break;
            lExpr = fExpr->bin.right->bin.left;
            if (!(lType = lStructHeld(fData, fTable, &lExpr)))
                break;
            fExpr->bin.right->bin.left = lExpr;
            fExpr->bin.right->common.type = lExpr->common.type;
            if ((lMethod = ImplementingMethod(lType, lSymb)) != NULL) {
                fExpr->bin.left->sym.symbol = lMethod;
                fExpr->bin.left->common.type = lMethod->type;
                fData->resolved++;
            }
        } else if (fExpr->bin.op == ASSIGN_GEN_OP && lIsInterface(fExpr->bin.left->common.type)) {
            // "i = a": a's value in i's hidden variable of a's struct
            lExpr = fExpr->bin.right;
            if (!(lType = lStructHeld(fData, fTable, &lExpr)))
                break;
            fExpr->bin.right = lExpr;
            if (!lInterfaceKey(fExpr->bin.left, &var, &index)) {
                if (!fData->failed)
                    SemanticError(Cg->pLastSourceLoc, ERROR___INTERFACE_TYPE);
                fData->failed = 1;
                break;
            }
            fExpr->bin.left = lHiddenVariable(fData, var, index, lType);
            fExpr->common.type = lType;
            lBind(fTable, var, index, lType);
        } else if (fExpr->bin.op == ASSIGN_GEN_OP && fExpr->bin.left->common.kind == SYMB_N) {
            // one made a hidden variable's in an earlier pass
            for (index = 0; index < lNumHidden; index++) {
                if (lHidden[index].hidden == fExpr->bin.left->sym.symbol) {
                    lBind(fTable, lHidden[index].var, lHidden[index].index,
                          fExpr->bin.left->common.type->str.unqualifiedtype);
                    break;
                }
            }
        }
        break;
    case TRINARY_N:
        lResolveExpr(fExpr->tri.arg1, fTable, fData);
        lResolveExpr(fExpr->tri.arg2, fTable, fData);
        lResolveExpr(fExpr->tri.arg3, fTable, fData);
        break;
    default:
        break;
    }
} // lResolveExpr

static void lResolveStmts(stmt *fStmt, IfaceTable *fTable, IfaceData *fData)
{
    IfaceTable aTable, bTable;

    for (; fStmt; fStmt = fStmt->commonst.next) {
        Cg->lastSourceLoc = fStmt->commonst.loc;
        switch (fStmt->commonst.kind) {
        case EXPR_STMT:
            lResolveExpr(fStmt->exprst.exp, fTable, fData);
            break;
        case RETURN_STMT:
            lResolveExpr(fStmt->returnst.exp, fTable, fData);
            break;
        case DISCARD_STMT:
            lResolveExpr(fStmt->discardst.cond, fTable, fData);
            break;
        case IF_STMT:
            lResolveExpr(fStmt->ifst.cond, fTable, fData);
            aTable = *fTable;
            bTable = *fTable;
            lResolveStmts(fStmt->ifst.thenstmt, &aTable, fData);
            lResolveStmts(fStmt->ifst.elsestmt, &bTable, fData);
            lMerge(fTable, &aTable, &bTable);
            break;
        case WHILE_STMT:
            lResolveExpr(fStmt->whilest.cond, fTable, fData);
            aTable = *fTable;
            lResolveStmts(fStmt->whilest.body, &aTable, fData);
            bTable = *fTable;
            lMerge(fTable, &bTable, &aTable);
            break;
        case DO_STMT:
            lResolveStmts(fStmt->whilest.body, fTable, fData);
            lResolveExpr(fStmt->whilest.cond, fTable, fData);
            break;
        case FOR_STMT:
            lResolveStmts(fStmt->forst.init, fTable, fData);
            lResolveExpr(fStmt->forst.cond, fTable, fData);
            aTable = *fTable;
            lResolveStmts(fStmt->forst.body, &aTable, fData);
            lResolveStmts(fStmt->forst.step, &aTable, fData);
            bTable = *fTable;
            lMerge(fTable, &bTable, &aTable);
            break;
        case BLOCK_STMT:
            lResolveStmts(fStmt->blockst.body, fTable, fData);
            break;
        default:
            break;
        }
    }
} // lResolveStmts

/*
 * ResolveInterfaceCalls() - Make the calls through interfaces calls of the structs' methods:
 *         how many it made (to inline), -1 after an error, -2 if what is left waits for loops
 *         to be unrolled (not final).
 */

int ResolveInterfaceCalls(Scope *fScope, stmt *body, int final)
{
    IfaceTable lTable;
    IfaceData lData;

    lTable.n = 0;
    lData.masterScope = fScope;
    lData.final = final;
    lData.resolved = 0;
    lData.deferred = 0;
    lData.failed = 0;
    lResolveStmts(body, &lTable, &lData);
    if (lData.failed)
        return -1;
    if (lData.resolved)
        return lData.resolved;
    return lData.deferred ? -2 : 0;
} // ResolveInterfaceCalls

///////////////////////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////// End of inline.c ///////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////
