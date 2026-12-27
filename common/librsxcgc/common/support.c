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
// support.c
//

#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "slglobals.h"
#include "rsx_codegen.h"    // half and fixed

static Symbol *lMethodThis;         // in a method's body: its "this"
static Scope *lMethodLocals;        // ... and its scope
static Scope *lMethodStructScope;   // a method defined in its struct: the struct's scope

/*
 * ResetSupportState() - Forget the method being defined (a compilation can end inside one).
 */

void ResetSupportState(void)
{
    lMethodThis = NULL;
    lMethodLocals = NULL;
    lMethodStructScope = NULL;
} // ResetSupportState

dtype CurrentDeclTypeSpecs = { 0, };

#undef PICK
#define PICK(a, b, c, d, e) d

const nodekind NodeKind[] = {
    OPCODE_TABLE
};

#undef PICK

#define PICK(a, b, c, d, e) c

int const opcode_atom[] = {
    OPCODE_TABLE
};

#undef PICK

/*
 * NewDeclNode() - Create a new declaration node.
 *
 */
 
decl *NewDeclNode(SourceLoc *loc, int atom, dtype *type)
{
    decl *pdecl;

    pdecl = (decl *) malloc(sizeof(decl));
    pdecl->kind = DECL_N;
    pdecl->loc = *loc;
    pdecl->name = atom;
    pdecl->semantics = 0;
    pdecl->type = *type;
    pdecl->next = NULL;
    pdecl->symb = NULL;
    pdecl->params = NULL;
    pdecl->initexpr = NULL;
    pdecl->ofStruct = NULL;
    return pdecl;
} // NewDeclNode

/*
 * NewSymbNode() - Create a new symbol node.
 *
 */
 
symb *NewSymbNode(opcode op, Symbol *fSymb)
{
    symb *psymb;

    assert(NodeKind[op] == SYMB_N);
    psymb = (symb *) malloc(sizeof(symb));
    psymb->kind = SYMB_N;
    psymb->type = fSymb->type;
    psymb->IsLValue = 1;
    if (GetQualifiers(psymb->type) & TYPE_QUALIFIER_CONST) {
        psymb->IsConst = 1;
    } else {
        psymb->IsConst = 0;
    }
    psymb->HasSideEffects = 0;
    psymb->op = op;
    psymb->symbol = fSymb;
    return psymb;
} // NewSymbNode

/*
 * NewIConstNode() - Create a new integer constant node.
 *
 */
 
constant *NewIConstNode(opcode op, int fval, int base)
{
    constant *pconst;

    assert(NodeKind[op] == CONST_N);
    pconst = (constant *) malloc(sizeof(constant));
    pconst->kind = CONST_N;
    pconst->type = GetStandardType(base, 0, 0);
    pconst->IsLValue = 0;
    pconst->IsConst = 0;
    pconst->HasSideEffects = 0;
    pconst->op = op;
    pconst->subop = SUBOP__(base);
    pconst->val[0].i = fval;
    pconst->tempptr[0] = 0;
    return pconst;
} // NewIConstNode

/*
 * NewBConstNode() - Create a new Boolean constant node.
 *
 */
 
constant *NewBConstNode(opcode op, int fval, int base)
{
    constant *pconst;

    assert(NodeKind[op] == CONST_N);
    pconst = (constant *) malloc(sizeof(constant));
    pconst->kind = CONST_N;
    pconst->type = GetStandardType(base, 0, 0);
    pconst->IsLValue = 0;
    pconst->IsConst = 0;
    pconst->HasSideEffects = 0;
    pconst->op = op;
    pconst->subop = SUBOP__(base);
    pconst->val[0].i = fval;
    pconst->tempptr[0] = 0;
    return pconst;
} // NewBConstNode

/*
 * NewFConstNode() - Create a new floating point constant node.
 *
 */
 
constant *NewFConstNode(opcode op, float fval, int base)
{
    constant *pconst;

    assert(NodeKind[op] == CONST_N);
    pconst = (constant *) malloc(sizeof(constant));
    pconst->kind = CONST_N;
    pconst->type = GetStandardType(base, 0, 0);
    pconst->IsLValue = 0;
    pconst->IsConst = 0;
    pconst->HasSideEffects = 0;
    pconst->op = op;
    pconst->subop = SUBOP__(base);
    pconst->val[0].f = fval;
    pconst->tempptr[0] = 0;
    return pconst;
} // NewFConstNode

/*
 * NewFConstNodeV() - Create a new floating point constant vector node.
 *
 */
 
constant *NewFConstNodeV(opcode op, float *fval, int len, int base)
{
    constant *pconst;
    int ii;

    assert(NodeKind[op] == CONST_N);
    pconst = (constant *) malloc(sizeof(constant));
    pconst->kind = CONST_N;
    pconst->type = GetStandardType(base, len, 0);
    pconst->IsLValue = 0;
    pconst->IsConst = 0;
    pconst->HasSideEffects = 0;
    pconst->op = op;
    pconst->subop = SUBOP_V(len, base);
    for (ii = 0; ii < len; ii++)
        pconst->val[ii].f = fval[ii];
    pconst->tempptr[0] = 0;
    return pconst;
} // NewFConstNodeV

/*
 * NewUnopNode() - Create a unary op node.
 *
 */
 
unary *NewUnopNode(opcode op, expr *arg)
{
    unary *pun;

    assert(NodeKind[op] == UNARY_N);
    pun = (unary *) malloc(sizeof(unary));
    pun->kind = UNARY_N;
    pun->type = UndefinedType;
    pun->IsLValue = 0;
    pun->IsConst = 0;
    pun->HasSideEffects = 0;
    if (arg)
        pun->HasSideEffects = arg->common.HasSideEffects;
    pun->op = op;
    pun->subop = 0;
    pun->arg = arg;
    pun->tempptr[0] = 0;
    return pun;
} // NewUnopNode

/*
 * NewUnopSubNode() - Create a unary op node.
 *
 */
 
unary *NewUnopSubNode(opcode op, int subop, expr *arg)
{
    unary *pun;

    assert(NodeKind[op] == UNARY_N);
    pun = (unary *) malloc(sizeof(unary));
    pun->kind = UNARY_N;
    pun->type = UndefinedType;
    pun->IsLValue = 0;
    pun->IsConst = 0;
    pun->HasSideEffects = 0;
    if (arg)
        pun->HasSideEffects = arg->common.HasSideEffects;
    pun->op = op;
    pun->subop = subop;
    pun->arg = arg;
    pun->tempptr[0] = 0;
    return pun;
} // NewUnopSubNode

/*
 * NewBinopNode() - Create a binary op node.
 *
 */
 
binary *NewBinopNode(opcode op, expr *left, expr *right)
{
    binary *pbin;

    assert(NodeKind[op] == BINARY_N);
    pbin = (binary *) malloc(sizeof(binary));
    pbin->kind = BINARY_N;
    pbin->type = UndefinedType;
    pbin->IsLValue = 0;
    pbin->IsConst = 0;
    pbin->HasSideEffects = 0;
    if (left)
        pbin->HasSideEffects = left->common.HasSideEffects;
    if (right)
        pbin->HasSideEffects |= right->common.HasSideEffects;
    pbin->op = op;
    pbin->subop = 0;
    pbin->left = left;
    pbin->right = right;
    pbin->tempptr[0] = 0;
    pbin->tempptr[1] = 0;
    return pbin;
} // NewBinopNode

/*
 * NewBinopSubNode() - Create a binary op node.
 *
 */
 
binary *NewBinopSubNode(opcode op, int subop, expr *left, expr *right)
{
    binary *pbin;

    assert(NodeKind[op] == BINARY_N);
    pbin = (binary *) malloc(sizeof(binary));
    pbin->kind = BINARY_N;
    pbin->type = UndefinedType;
    pbin->IsLValue = 0;
    pbin->IsConst = 0;
    pbin->HasSideEffects = 0;
    if (left)
        pbin->HasSideEffects = left->common.HasSideEffects;
    if (right)
        pbin->HasSideEffects |= right->common.HasSideEffects;
    pbin->op = op;
    pbin->subop = subop;
    pbin->left = left;
    pbin->right = right;
    pbin->tempptr[0] = 0;
    pbin->tempptr[1] = 0;
    return pbin;
} // NewBinopSubNode

/*
 * NewTriopNode() - Create a trinary op node.
 *
 */
 
trinary *NewTriopNode(opcode op, expr *arg1, expr *arg2, expr *arg3)
{
    trinary *ptri;

    assert(NodeKind[op] == TRINARY_N);
    ptri = (trinary *) malloc(sizeof(trinary));
    ptri->kind = TRINARY_N;
    ptri->type = UndefinedType;
    ptri->IsLValue = 0;
    ptri->IsConst = 0;
    ptri->HasSideEffects = 0;
    if (arg1)
        ptri->HasSideEffects = arg1->common.HasSideEffects;
    if (arg2)
        ptri->HasSideEffects |= arg2->common.HasSideEffects;
    if (arg3)
        ptri->HasSideEffects |= arg3->common.HasSideEffects;
    ptri->op = op;
    ptri->subop = 0;
    ptri->arg1 = arg1;
    ptri->arg2 = arg2;
    ptri->arg3 = arg3;
    ptri->tempptr[0] = 0;
    ptri->tempptr[1] = 0;
    ptri->tempptr[2] = 0;
    return ptri;
} // NewTriopNode

/*
 * NewTriopSubNode() - Create a trinary op node.
 *
 */
 
trinary *NewTriopSubNode(opcode op, int subop, expr *arg1, expr *arg2, expr *arg3)
{
    trinary *ptri;

    assert(NodeKind[op] == TRINARY_N);
    ptri = (trinary *) malloc(sizeof(trinary));
    ptri->kind = TRINARY_N;
    ptri->type = UndefinedType;
    ptri->IsLValue = 0;
    ptri->IsConst = 0;
    ptri->HasSideEffects = 0;
    if (arg1)
        ptri->HasSideEffects = arg1->common.HasSideEffects;
    if (arg2)
        ptri->HasSideEffects |= arg2->common.HasSideEffects;
    if (arg3)
        ptri->HasSideEffects |= arg3->common.HasSideEffects;
    ptri->op = op;
    ptri->subop = subop;
    ptri->arg1 = arg1;
    ptri->arg2 = arg2;
    ptri->arg3 = arg3;
    ptri->tempptr[0] = 0;
    ptri->tempptr[1] = 0;
    ptri->tempptr[2] = 0;
    return ptri;
} // NewTriopSubNode

/*
 * DupSymbNode() - Duplicate a symb op node.
 *
 */
 
symb *DupSymbNode(const symb *fsymb)
{
    symb *lsymb;

    lsymb = (symb *) malloc(sizeof(symb));
    *lsymb = *fsymb;
    return lsymb;
} // DupSymbNode

/*
 * DupConstNode() - Duplicate a constant op node.
 *
 */
 
constant *DupConstNode(const constant *fconst)
{
    constant *lconst;

    lconst = (constant *) malloc(sizeof(constant));
    *lconst = *fconst;
    return lconst;
} // DupConstNode

/*
 * DupUnaryNode() - Duplicate a unary op node.
 *
 */
 
unary *DupUnaryNode(const unary *fun)
{
    unary *lun;

    lun = (unary *) malloc(sizeof(unary));
    *lun = *fun;
    return lun;
} // DupUnaryNode

/*
 * DupBinaryNode() - Duplicate a binary op node.
 *
 */
 
binary *DupBinaryNode(const binary *fbin)
{
    binary *lbin;

    lbin = (binary *) malloc(sizeof(binary));
    *lbin = *fbin;
    return lbin;
} // DupBinaryNode

/*
 * DupTrinaryNode() - Duplicate a trinary op node.
 *
 */
 
trinary *DupTrinaryNode(const trinary *ftri)
{
    trinary *ltri;

    ltri = (trinary *) malloc(sizeof(trinary));
    *ltri = *ftri;
    return ltri;
} // DupTrinaryNode


/*
 * DupNode() - Duplicate a expression node.
 *
 */
 
expr *DupNode(const expr *fExpr)
{
    switch (fExpr->common.kind) {
    case SYMB_N: return (expr *) DupSymbNode(&fExpr->sym);
    case CONST_N: return (expr *) DupConstNode(&fExpr->co);
    case UNARY_N: return (expr *) DupUnaryNode(&fExpr->un);
    case BINARY_N: return (expr *) DupBinaryNode(&fExpr->bin);
    case TRINARY_N: return (expr *) DupTrinaryNode(&fExpr->tri);
    }

    FatalError("unsupported node type in DupNode");
    return NULL;
} // DupNode


/*
 * NewExprStmt() - Create an expression statement.
 *
 */
 
expr_stmt *NewExprStmt(SourceLoc *loc, expr *fExpr)
{
    expr_stmt *lStmt;

    lStmt = (expr_stmt *) malloc(sizeof(expr_stmt));
    lStmt->kind = EXPR_STMT;
    lStmt->next = NULL;
    lStmt->loc = *loc;
    lStmt->exp = fExpr;
    return lStmt;
} // NewExprStmt

/*
 * NewIfStmt() - Create an expression statement.
 *
 */
 
if_stmt *NewIfStmt(SourceLoc *loc, expr *fExpr, stmt *thenstmt, stmt *elsestmt)
{
    if_stmt *lStmt;

    lStmt = (if_stmt *) malloc(sizeof(if_stmt));
    lStmt->kind = IF_STMT;
    lStmt->next = NULL;
    lStmt->loc = *loc;
    lStmt->cond = fExpr;
    lStmt->thenstmt = thenstmt;
    lStmt->elsestmt = elsestmt;
    return lStmt;
} // NewIfStmt

/*
 * NewIfStmt() - Create an expression statement.
 *
 */
 
if_stmt *SetThenElseStmts(SourceLoc *loc, stmt *ifstmt, stmt *thenstmt, stmt *elsestmt)
{
    if_stmt *lStmt;

    lStmt = (if_stmt *) ifstmt;
    assert(lStmt->kind == IF_STMT);
    lStmt->thenstmt = thenstmt;
    lStmt->elsestmt = elsestmt;
    return lStmt;
} // NewIfStmt

/*
 * NewWhileStmt() - Create a while statement.
 *
 */
 
while_stmt *NewWhileStmt(SourceLoc *loc, stmtkind kind, expr *fExpr, stmt *body)
{
    while_stmt *lStmt;

    lStmt = (while_stmt *) malloc(sizeof(while_stmt));
    lStmt->kind = kind;
    lStmt->next = NULL;
    lStmt->loc = *loc;
    lStmt->cond = fExpr;
    lStmt->body = body;
    return lStmt;
} // NewWhileStmt

/*
 * NewForStmt() - Create a for statement.
 *
 */
 
for_stmt *NewForStmt(SourceLoc *loc, stmt *fexpr1, expr *fexpr2, stmt *fexpr3, stmt *body)
{
    for_stmt *lStmt;

    lStmt = (for_stmt *) malloc(sizeof(for_stmt));
    lStmt->kind = FOR_STMT;
    lStmt->next = NULL;
    lStmt->loc = *loc;
    lStmt->init = fexpr1;
    lStmt->cond = fexpr2;
    lStmt->step = fexpr3;
    lStmt->body = body;
    return lStmt;
} // NewForStmt

/*
 * NewBlockStmt() - Create a block statement.
 *
 */
 
block_stmt *NewBlockStmt(SourceLoc *loc, stmt *fStmt)
{
    block_stmt *lStmt;

    lStmt = (block_stmt *) malloc(sizeof(block_stmt));
    lStmt->kind = BLOCK_STMT;
    lStmt->next = NULL;
    lStmt->loc = *loc;
    lStmt->body = fStmt;
    return lStmt;
} // NewBlockStmt

/*
 * NewReturnStmt() - Create an expression statement.
 *
 */
 
return_stmt *NewReturnStmt(SourceLoc *loc, Scope *fScope, expr *fExpr)
{
    return_stmt *lStmt;
    expr *lExpr;

    if (fScope) {
        while (fScope->level > 2 && fScope->parent)
            fScope = fScope->parent;    // (the enclosing scope: next is the list of all scopes)
        fScope->HasReturnStmt = 1;
        if (fScope->returnType) {
            if (IsVoid(fScope->returnType)) {
                if (fExpr) {
                    SemanticError(loc, ERROR___VOID_FUN_RETURNS_VALUE);
                }
            } else if (!fExpr) {
                SemanticError(loc, ERROR___RETURN_EXPR_INCOMPAT);
            } else if (fScope->returnType != UndefinedType) {
                if (ConvertType(fExpr, fScope->returnType, fExpr->common.type, &lExpr, 0, 0)) {
                    fExpr = lExpr;
                } else {
                    SemanticError(loc, ERROR___RETURN_EXPR_INCOMPAT);
                }
            }
        }
    }
    lStmt = (return_stmt *) malloc(sizeof(return_stmt));
    lStmt->kind = RETURN_STMT;
    lStmt->next = NULL;
    lStmt->loc = *loc;
    lStmt->exp = fExpr;
    return lStmt;
} // NewReturnStmt

/*
 * NewDiscardStmt() - Create a discard statement.
 *
 */
 
discard_stmt *NewDiscardStmt(SourceLoc *loc, expr *fExpr)
{
    discard_stmt *lStmt;
    int len;

    lStmt = (discard_stmt *) malloc(sizeof(discard_stmt));
    lStmt->kind = DISCARD_STMT;
    lStmt->next = NULL;
    lStmt->loc = *loc;
    if (fExpr && fExpr->common.kind == UNARY_N && fExpr->un.op == KILL_OP) {
        // a copy of a discard statement (inliner, unroller): its condition is wrapped already
        lStmt->cond = fExpr;
        return lStmt;
    }
    if (fExpr && IsVector(fExpr->common.type, &len)) {
        /* empty */ ;
    } else {
        len = 0;
    }
    fExpr = (expr *) NewUnopSubNode(KILL_OP, SUBOP_V(len, TYPE_BASE_BOOLEAN), fExpr);
    lStmt->cond = fExpr;
    return lStmt;
} // NewDiscardStmt

/*
 * NewCommentStmt() - Create a comment statement.
 *
 */
 
comment_stmt *NewCommentStmt(SourceLoc *loc, const char *str)
{
    comment_stmt *lStmt;

    lStmt = (comment_stmt *) malloc(sizeof(comment_stmt));
    lStmt->kind = COMMENT_STMT;
    lStmt->next = NULL;
    lStmt->loc = *loc;
    lStmt->str = AddAtom(atable, str);
    return lStmt;
} // NewCommentStmt

/*
 * NewJumpStmt() - Create a break or continue statement.
 *
 */

stmt *NewJumpStmt(SourceLoc *loc, stmtkind kind)
{
    common_stmt *lStmt;

    lStmt = (common_stmt *) malloc(sizeof(common_stmt));
    lStmt->kind = kind;
    lStmt->next = NULL;
    lStmt->loc = *loc;
    return (stmt *) lStmt;
} // NewJumpStmt

/************************************* dtype functions: *************************************/

/*
 * GetTypePointer() - Strange function that returns a pointer to the type defined by it's
 *         argument.  There are 2 cases:
 *
 * A) IsDerived is TRUE:  This type is a stack-frame resident copy of another type.
 *          It has been modified by a qualifier, etc., and does not have a copy in the heap.
 *          Copy the contents into a freshly malloc'ed type and return it's address.
 * B) IsDerived is FALSE: This type is the same as that pointed to by "base".  Return "base".
 */

Type *GetTypePointer(SourceLoc *loc, const dtype *fDtype)
{
    Type *pType;

    if (fDtype) {
        if (fDtype->IsDerived) {
            if (Cg->theHAL->CheckDeclarators(loc, fDtype))
                ; /* empty statement */
            pType = NewType(0, 0);
            *pType = fDtype->type;
            pType->properties &= ~(TYPE_MISC_TYPEDEF | TYPE_MISC_PACKED_KW);
            pType->co.size = Cg->theHAL->GetSizeof(pType);
        } else {
            pType = fDtype->basetype;
        }
    } else {
        pType = UndefinedType;
    }
    return pType;
} // GetTypePointer

/*
 * SetDType() - Set the fields of a dtype to match a type.
 *
 */

dtype *SetDType(dtype *fDtype, Type *fType)
{
    fDtype->basetype = fType;
    fDtype->IsDerived = 0;
    fDtype->numNewDims = 0;
    fDtype->storageClass = SC_UNKNOWN;
    fDtype->type = *fType;
    return fDtype;
} // SetDType

/*
 * NewDType() - Initialize the fields of a dtype.
 *
 */

dtype *NewDType(dtype *fDtype, Type *baseType, int category)
{
    fDtype->basetype = baseType;
    fDtype->IsDerived = 1;
    fDtype->numNewDims = 0;
    fDtype->storageClass = SC_UNKNOWN;
    InitType(&fDtype->type);
    fDtype->type.properties = category;
    return fDtype;
} // NewDType

/*
 * SetTypeCategory() - Set the category of a type.  Issue an error if it's already set to a
 *         conflicting category.
 *
 * Returns: TRUE if O.K.
 *
 */

int SetTypeCategory(SourceLoc *loc, int atom, dtype *fType, int category, int Force)
{
    int lcategory;

    lcategory = fType->type.properties & TYPE_CATEGORY_MASK;
    if (Force || lcategory == TYPE_CATEGORY_NONE) {
        fType->type.properties &= ~TYPE_CATEGORY_MASK;
        fType->type.properties |= category;
        fType->IsDerived = 1;
    } else {
        if (lcategory != category) {
            SemanticError(loc, ERROR_S_CONFLICTING_DECLARATION, GetAtomString(atable, atom));
            return 0;
        }
    }
    return 1;
} // SetTypeCategory

/*
 * SetTypeQualifiers() - Set a type's qualifier bits.  Issue an error if any bit is already set.
 *
 * Returns: TRUE if O.K.
 *
 */

int SetTypeQualifiers(SourceLoc *loc, dtype *fType, int qualifiers)
{
    int lqualifiers;

    qualifiers &= TYPE_QUALIFIER_MASK;
    lqualifiers = fType->type.properties & TYPE_QUALIFIER_MASK;
    if (lqualifiers & qualifiers) {
        SemanticWarning(loc, WARNING___QUALIFIER_SPECIFIED_TWICE);
    }
    if (lqualifiers != qualifiers) {
        fType->type.properties |= qualifiers & TYPE_QUALIFIER_MASK;
        fType->IsDerived = 1;
        if ((fType->type.properties & (TYPE_QUALIFIER_CONST | TYPE_QUALIFIER_OUT)) ==
            (TYPE_QUALIFIER_CONST | TYPE_QUALIFIER_OUT))
        {
            SemanticError(loc, ERROR___CONST_OUT_INVALID);
        }
    }
    return 1;
} // SetTypeCategory

/*
 * SetTypeDomain() - Set the domain of a type.  Issue an error if it's already set to a
 *         conflicting domain.
 *
 * Returns: TRUE if O.K.
 *
 */

int SetTypeDomain(SourceLoc *loc, dtype *fType, int domain)
{
    int ldomain;

    ldomain = fType->type.properties & TYPE_DOMAIN_MASK;
    if (ldomain == TYPE_DOMAIN_UNKNOWN) {
        fType->type.properties &= ~TYPE_DOMAIN_MASK;
        fType->type.properties |= domain;
        fType->IsDerived = 1;
    } else {
        if (ldomain == domain) {
            SemanticWarning(loc, WARNING___DOMAIN_SPECIFIED_TWICE);
        } else {
            SemanticError(loc, ERROR___CONFLICTING_DOMAIN);
            return 0;
        }
    }
    return 1;
} // SetTypeDomain

/*
 * SetTypeMisc() - Set a bit in the misc field a type.  Issue an error if it's already set.
 *
 * Returns: TRUE if O.K.
 *
 */

int SetTypeMisc(SourceLoc *loc, dtype *fType, int misc)
{
    if (fType) {
        if (fType->type.properties & misc) {
            SemanticError(loc, ERROR___REPEATED_TYPE_ATTRIB);
            return 0;
        }
        if (misc & ~TYPE_MISC_TYPEDEF)
            fType->IsDerived = 1;
        fType->type.properties |= misc;
        return 1;
    }
    return 0;
} // SetTypeMisc

/*
 * SetTypePacked() - Add the PAKED attribute to a type specifier.  Issue an error if it's already set.
 *
 * Returns: TRUE if O.K.
 *
 */

int SetTypePacked(SourceLoc *loc, dtype *fType)
{
    if (fType) {
		if (fType->type.properties & TYPE_MISC_PACKED_KW) {
			SemanticError(loc, ERROR___REPEATED_TYPE_ATTRIB);
			return 0;
        }
        fType->type.properties |= TYPE_MISC_PACKED | TYPE_MISC_PACKED_KW;
        return 1;
    }
    return 0;
} // SetTypePacked

/*
 * SetStorageClass() - Set the storage class of a type.  Issue an error if it's already set to
 *         a conflicting value.
 *
 * Returns: TRUE if O.K.
 *
 */

int SetStorageClass(SourceLoc *loc, dtype *fType, int storage)
{
    fType->type.properties;
    if (fType->storageClass == SC_UNKNOWN) {
        fType->storageClass = (StorageClass) storage;
    } else {
        if (fType->storageClass == (StorageClass) storage) {
            SemanticError(loc, ERROR___STORAGE_SPECIFIED_TWICE);
            return 0;
        } else {
            SemanticError(loc, ERROR___CONFLICTING_STORAGE);
            return 0;
        }
    }
    return 1;
} // SetStorageClass

/********************************** Parser Semantic Rules: ***********************************/

/*
 * Initializer() - Create an EXPR_LIST_OP node with an expression argument.
 *
 */
 
static int lIsArrayConstructor(expr *fExpr);
static int lIsBraceList(expr *fExpr);

expr *Initializer(SourceLoc *loc, expr *fExpr)
{
    expr *lExpr;

    if (lIsArrayConstructor(fExpr))     // "float a[2] = float[2](x, y)" is "= { x, y }"
        fExpr = fExpr->bin.right->sym.symbol->details.var.init;
    lExpr = (expr *) NewBinopNode(EXPR_LIST_OP, fExpr, NULL);
    return lExpr;
} // Initilaizer

/*
 * NewArrayConstructor() - "float[3](x, y, z)": a temporary assigned the elements, "(t[0] = x,
 *         t[1] = y, t[2] = z, t)", its list kept for Initializer(). size is 0 if not given.
 */

static int lIsArrayConstructor(expr *fExpr)
{
    return fExpr && fExpr->common.kind == BINARY_N && fExpr->bin.op == COMMA_OP &&
           fExpr->bin.right->common.kind == SYMB_N &&
           (fExpr->bin.right->sym.symbol->properties & SYMB_IS_ARRAY_VALUE);
} // lIsArrayConstructor

expr *NewArrayConstructor(SourceLoc *loc, Type *fType, int size, expr *list)
{
    expr *lExpr, *result = NULL, *lAssign;
    Symbol *lSymb;
    Type *lType;
    int n, k;

    for (n = 0, lExpr = list; lExpr; lExpr = lExpr->bin.right)
        n++;
    if (size > 0 && n != size) {
        if (n < size)
            SemanticError(loc, ERROR___TOO_LITTLE_DATA);
        else
            SemanticError(loc, ERROR___TOO_MUCH_DATA);
        n = size;
    }
    lType = NewType(TYPE_CATEGORY_ARRAY | GetBase(fType), 0);
    lType->arr.eltype = fType;
    lType->arr.numels = n;
    lSymb = UniqueSymbol(CurrentScope, lType, VARIABLE_S);
    lSymb->properties |= SYMB_IS_ARRAY_VALUE;
    lSymb->details.var.init = list;
    for (k = 0, lExpr = list; lExpr && k < n; lExpr = lExpr->bin.right, k++) {
        if (lIsBraceList(lExpr->bin.left))
            continue;                   // an initializer's only: "S[2]({ a, b }, { c, d })"
        lAssign = NewSimpleAssignment(loc, NewIndexOperator(loc, (expr *) NewSymbNode(VARIABLE_OP, lSymb),
                                          (expr *) NewIConstNode(ICONST_OP, k, TYPE_BASE_INT)),
                                      lExpr->bin.left, 1);
        lAssign->common.HasSideEffects = 1;
        result = result ? (expr *) NewBinopNode(COMMA_OP, result, lAssign) : lAssign;
    }
    result = (expr *) NewBinopNode(COMMA_OP, result, (expr *) NewSymbNode(VARIABLE_OP, lSymb));
    result->common.type = lType;
    result->common.HasSideEffects = 1;
    return result;
} // NewArrayConstructor

/*
 * InitializerList() - Add an expression to a list of expressions.  Either can be NULL.
 *
 * Assumes that the nodes on list are EXPR_LIST_OP binary nodes.
 *
 */
 
expr *InitializerList(SourceLoc *loc, expr *list, expr *last)
{
    expr *lExpr;

    if (list) {
        if (last) {
            lExpr = list;
            while (lExpr->bin.right)
                lExpr = lExpr->bin.right;
            lExpr->bin.right = last;
        }
        return list;
    } else {
        return last;
    }
} // InitializerList

/*
 * ArgumentList() - Add an actual argument to a list of parameters.
 *
 */

expr *ArgumentList(SourceLoc *loc, expr *flist, expr *fExpr)
{
    expr *lExpr, *nExpr;

    nExpr = (expr *) NewBinopNode(FUN_ARG_OP, fExpr, NULL);
    nExpr->common.type = fExpr->common.type;
    nExpr->common.IsLValue = IsLValue(fExpr);
    if (GetQualifiers(nExpr->common.type) & TYPE_QUALIFIER_CONST) {
        nExpr->common.IsConst = 1;
    } else {
        nExpr->common.IsConst = 0;
    }
    if (flist) {
        lExpr = flist;
        while (lExpr->bin.right)
            lExpr = lExpr->bin.right;
        lExpr->bin.right = nExpr;
        return flist;
    } else {
        return nExpr;
    }
} // ArgumentList

/*
 * ExpressionList() - Add an expression to the end of a list of expressions..
 *
 */

expr *ExpressionList(SourceLoc *loc, expr *fList, expr *fExpr)
{
    expr *lExpr, *nExpr;

    nExpr = (expr *) NewBinopNode(EXPR_LIST_OP, fExpr, NULL);
    nExpr->common.type = fExpr->common.type;
    if (fList) {
        lExpr = fList;
        while (lExpr->bin.right)
            lExpr = lExpr->bin.right;
        lExpr->bin.right = nExpr;
        return fList;
    } else {
        return nExpr;
    }
} // ExpressionList

/*
 * AddDecl() - Add a declaration to a list of declarations.  Either can be NULL.
 *
 */
 
decl *AddDecl(decl *first, decl *last)
{
    decl *lDecl;

    if (first) {
        if (last) {
            lDecl = first;
            while (lDecl->next)
                lDecl = lDecl->next;
            lDecl->next = last;
        }
        return first;
    } else {
        return last;
    }
} // AddDecl

/*
 * AddStmt() - Add a list of statements to then end of another list.  Either can be NULL.
 *
 */
 
stmt *AddStmt(stmt *first, stmt *last)
{
    stmt *lStmt;

    if (first) {
        if (last) {
            lStmt = first;
            while (lStmt->exprst.next)
                lStmt = lStmt->exprst.next;
            lStmt->exprst.next = last;
        }
        return first;
    } else {
        return last;
    }
} // AddStmt

/*
 * CheckStatement() - See if this statement is supported by the target profile.
 *
 */

stmt *CheckStmt(stmt *fStmt)
{
    // Can't do it here.  Must wait until we know which functions are being used.
    //if (fStmt)
    //    theHAL->CheckStatement(&fStmt->commonst.loc, fStmt);
    return fStmt;
} // CheckStmt

/*
 * Function_Definition_Header() - Combine function <declaration_specifiers> and <declarator>.
 *
 */

decl *Function_Definition_Header(SourceLoc *loc, decl *fDecl)
{
    Symbol *lSymb = fDecl->symb;
    Symbol *formals;
    int ccount;
    int InProgram;
    int category, domain, qualifiers;
    Type *retType;

    if (IsFunction(lSymb)) {
        if (fDecl->type.type.properties & TYPE_MISC_ABSTRACT_PARAMS) {
            // "f()" in a definition declares no parameters, as "f(void)" does (Cg, C++)
            fDecl->type.type.properties &= ~TYPE_MISC_ABSTRACT_PARAMS;
            lSymb->type->properties &= ~TYPE_MISC_ABSTRACT_PARAMS;
        }
        if (lSymb->details.fun.statements) {
            SemanticError(loc, ERROR_S_FUN_ALREADY_DEFINED,
                          GetAtomString(atable, fDecl->name));
        }
        if (Cg->theHAL->entryName == fDecl->name && !(lSymb->properties & SYMB_IS_METHOD)) {
            InProgram = 1;
            fDecl->type.type.properties |= TYPE_MISC_PROGRAM;
            lSymb->details.fun.locals->pid = Cg->theHAL->pid;
        } else {
            InProgram = 0;
        }
        retType = lSymb->type->fun.rettype;
        ccount = 0;
        formals = lSymb->details.fun.params;
        while (formals) {
            category = GetCategory(formals->type);
            domain = GetDomain(formals->type);
            qualifiers = GetQualifiers(formals->type);
            if (qualifiers & TYPE_QUALIFIER_OUT)
                lSymb->details.fun.HasOutParams = 1;
            formals = formals->next;
        }
        if (lSymb->properties & SYMB_IS_METHOD) {
            // a method's body: in the global scope, also a struct's declared in a function (a
            // method defined in its struct leaves it until EndMethodDefinition), names first
            // those of its struct's members
            lMethodThis = lSymb->details.fun.params;
            lMethodLocals = lSymb->details.fun.locals;
            if (CurrentScope->IsStructScope) {
                lMethodStructScope = CurrentScope;
                CurrentScope = GlobalScope;
            }
        }
#if 000 // Can't warn anymore -- could be writing to a global variable
        if (!lSymb->details.fun.HasOutParams && IsVoid(retType)) {
            SemanticWarning(loc, WARNING_S_VOID_FUN_HAS_NO_OUT_ARGS,
                          GetAtomString(atable, fDecl->name));
        }
#endif
        PushScope(lSymb->details.fun.locals); 
        if (!InProgram && !(lSymb->properties & SYMB_IS_METHOD))
            BeginFunctionMessages(lSymb);
    } else {
        SemanticError(loc, ERROR_S_NOT_A_FUN,
                      GetAtomString(atable, fDecl->name));
        PushScope(NewScope());
    }
    CurrentScope->funindex = ++NextFunctionIndex;
    return fDecl;
} // Function_Definition_Header

/*
 * lCheckInitializationData() - Check data in an init_declarator for compatibility
 *         with variable.
 */

/*
 * lGroupFlatList() - "float4x4 m = { 1, 0, 0, 0,  0, 1, 0, 0, ... }": a flat list of as many
 * scalars as the array of vectors has elements, grouped into one list per vector, as if it were
 * written "{ { 1, 0, 0, 0 }, ... }". Returns the list, regrouped or as it was.
 */

static int lIsFlatList(Type *vType, expr *lExpr)
{
    Type *eType = vType->arr.eltype;
    int vlen = vType->arr.numels, elen, n;
    expr *e;

    if (!eType || GetCategory(eType) != TYPE_CATEGORY_ARRAY || !eType->arr.eltype ||
        GetCategory(eType->arr.eltype) != TYPE_CATEGORY_SCALAR)
        return 0;
    elen = eType->arr.numels;
    for (n = 0, e = lExpr; e; e = e->bin.right, n++) {
        if (e->common.kind != BINARY_N || e->bin.op != EXPR_LIST_OP || !e->bin.left ||
            (e->bin.left->common.kind == BINARY_N && e->bin.left->bin.op == EXPR_LIST_OP) ||
            GetCategory(e->bin.left->common.type) != TYPE_CATEGORY_SCALAR)
            return 0;
    }
    return n == vlen * elen && elen > 1;
} // lIsFlatList

static expr *lGroupFlatList(Type *vType, expr *lExpr)
{
    int vlen = vType->arr.numels, elen, ii, jj;
    expr *e, *head = NULL, **tail = &head, *next;

    if (!lIsFlatList(vType, lExpr))
        return lExpr;
    elen = vType->arr.eltype->arr.numels;
    e = lExpr;
    for (ii = 0; ii < vlen; ii++) {
        *tail = (expr *) NewBinopNode(EXPR_LIST_OP, e, NULL);
        for (jj = 1; jj < elen; jj++)
            e = e->bin.right;
        next = e->bin.right;
        e->bin.right = NULL;
        e = next;
        tail = &(*tail)->bin.right;
    }
    return head;
} // lGroupFlatList

/* "{ ... }" in an initializer: a list of its items, each an EXPR_LIST node (a value is not) */
static int lIsBraceList(expr *fExpr)
{
    return fExpr && fExpr->common.kind == BINARY_N && fExpr->bin.op == EXPR_LIST_OP;
}

/*
 * Initializer lists as C takes them: braces left out ("float a[2][2] = { 1, 2, 3, 4 }"), and
 * vectors beside scalars in a vector's ("float4 a = { v.xy, 0, 1 }"). lFillItem() takes the
 * items for a variable of type fType from *cur on and returns them as one value or as a list
 * with every brace in its place, lCheckInitializationData's; NULL if they do not fit.
 */

static int lItemLength(expr *fExpr)
{
    int len;

    if (IsScalar(fExpr->common.type))
        return 1;
    return IsVector(fExpr->common.type, &len) ? len : 0;
} // lItemLength

static expr *lFillItem(SourceLoc *loc, Type *fType, expr **cur);
static int lIsRowOrColumn(Type *toType, Type *fromType);
static expr *lRowOrColumn(SourceLoc *loc, expr *fExpr, Type *vType);

static expr *lFillContents(SourceLoc *loc, Type *fType, expr **cur)
{
    expr *lExpr, *lHead = NULL, **lTail = &lHead;
    int ii, n, len, sum, vectors = 0;

    if (!*cur)
        return NULL;
    lExpr = (*cur)->bin.left;
    if (IsScalar(fType)) {
        if (lIsBraceList(lExpr))
            return lFillItem(loc, fType, cur);
        if (!lExpr || !IsScalar(lExpr->common.type))
            return NULL;
        *cur = (*cur)->bin.right;
        return lExpr;
    }
    if (!IsCategory(fType, TYPE_CATEGORY_ARRAY)) {      // a struct: a value of its type only
        if (!lExpr || lIsBraceList(lExpr) || !IsSameUnqualifiedType(lExpr->common.type, fType))
            return NULL;
        *cur = (*cur)->bin.right;
        return lExpr;
    }
    if (IsVector(fType, &n)) {
        for (sum = 0; sum < n; sum += len) {
            if (!*cur)
                return NULL;
            lExpr = (*cur)->bin.left;
            if (lIsBraceList(lExpr)) {
                lExpr = lFillItem(loc, fType->arr.eltype, cur);
                if (!lExpr)
                    return NULL;
                len = 1;
            } else {
                len = lExpr ? lItemLength(lExpr) : 0;
                if (!len)
                    return NULL;
                *cur = (*cur)->bin.right;
                if (!sum && len >= n)
                    return lExpr;       // (a longer one is cut)
            }
            vectors |= len > 1;
            lHead = ExpressionList(loc, lHead, lExpr);
        }
        if (sum > n)
            return NULL;
        return vectors ? NewVectorConstructor(loc, GetStandardType(GetBase(fType), n, 0), lHead) : lHead;
    }
    if (lExpr && !lIsBraceList(lExpr) && IsSameUnqualifiedType(lExpr->common.type, fType)) {
        *cur = (*cur)->bin.right;
        return lExpr;
    }
    for (ii = 0; ii < fType->arr.numels; ii++) {
        lExpr = lFillItem(loc, fType->arr.eltype, cur);
        if (!lExpr)
            return NULL;
        *lTail = (expr *) NewBinopNode(EXPR_LIST_OP, lExpr, NULL);
        lTail = &(*lTail)->bin.right;
    }
    return lHead;
} // lFillContents

static expr *lFillItem(SourceLoc *loc, Type *fType, expr **cur)
{
    expr *lExpr, *lList;

    if (!*cur)
        return NULL;
    if (!lIsBraceList((*cur)->bin.left))
        return lFillContents(loc, fType, cur);
    lList = (*cur)->bin.left;
    lExpr = lFillContents(loc, fType, &lList);
    if (lList)
        return NULL;                    // too much between these braces
    *cur = (*cur)->bin.right;
    return lExpr;
} // lFillItem

/*
 * lListFits() - Is this item a value for the type, or a list of as many items as it has
 *         elements, each of which fits?
 */

static int lListFits(Type *fType, expr *fExpr)
{
    int n = 0;

    if (!fExpr)
        return 0;
    if (!lIsBraceList(fExpr))
        return ConvertType(fExpr, fType, fExpr->common.type, NULL, 0, 0);
    if (!IsCategory(fType, TYPE_CATEGORY_ARRAY))
        return !IsScalar(fType);
    if (lIsFlatList(fType, fExpr))
        return 1;
    for (; fExpr; fExpr = fExpr->bin.right, n++) {
        if (!lListFits(fType->arr.eltype, fExpr->bin.left))
            return 0;
    }
    return n == fType->arr.numels;
} // lListFits

/*
 * lSizeFromList() - "float a[] = { ... }": as many elements as the list has.
 */

static void lSizeFromList(SourceLoc *loc, Symbol *fSymb, expr *fExpr)
{
    Type *lType = fSymb->type;
    expr *lList, *lItem, *lHead = NULL, **lTail = &lHead;
    int n = 0;

    if (!lIsBraceList(fExpr) || !lIsBraceList(fExpr->bin.left))
        return;
    for (lList = fExpr->bin.left; lList; n++) {
        lItem = lFillItem(loc, lType->arr.eltype, &lList);
        if (!lItem)
            return;
        *lTail = (expr *) NewBinopNode(EXPR_LIST_OP, lItem, NULL);
        lTail = &(*lTail)->bin.right;
    }
    fExpr->bin.left = lHead;
    lType = DupType(lType);
    lType->arr.numels = n;
    lType->arr.size = Cg->theHAL->GetSizeof(lType);
    fSymb->type = lType;
} // lSizeFromList

static int lCheckInitializationData(SourceLoc *loc, Type *vType, expr *dExpr, int IsGlobal)
{
    int category, base, ii, vlen, subop;
    expr *lExpr, *tExpr;

    if (!dExpr || !vType)
        return 0;
    base = GetBase(vType);
    category = GetCategory(vType);
    switch (category) {
    default:
    case TYPE_CATEGORY_NONE:
        return 0;
    case TYPE_CATEGORY_SCALAR:
        if (dExpr->common.kind == BINARY_N && dExpr->bin.op == EXPR_LIST_OP) {
            lExpr = FoldConstants(dExpr->bin.left);
            if (lExpr->common.kind == CONST_N) {
                if (ConvertType(lExpr, vType, lExpr->co.type, &tExpr, 1, 0)) {
                    dExpr->bin.left = tExpr;
                    return 1;
                } else {
                    SemanticError(loc, ERROR___INVALID_INITIALIZATION);
                    return 0;
                }
            } else {
#if 000 // RSG
                if (IsGlobal) {
                    SemanticError(loc, ERROR___NON_CONST_INITIALIZATION);
                    return 0;
                } else {
#endif // RSG
                    return 1;
#if 000 // RSG
                }
#endif // RSG
            }
        } else {
            SemanticError(loc, ERROR___INVALID_INITIALIZATION);
            return 0;
        }
    case TYPE_CATEGORY_ARRAY:
        vlen = vType->arr.numels;
        if (dExpr->common.kind == BINARY_N && dExpr->bin.op == EXPR_LIST_OP) {
            if (lIsBraceList(dExpr->bin.left) && !lListFits(vType, dExpr->bin.left)) {
                tExpr = dExpr->bin.left;
                lExpr = lFillContents(loc, vType, &tExpr);
                if (lExpr && !tExpr)
                    dExpr->bin.left = lExpr;
            }
            lExpr = dExpr->bin.left = lGroupFlatList(vType, dExpr->bin.left);
            if (!lExpr) {
                SemanticError(loc, ERROR___TOO_LITTLE_DATA);
                return 0;
            }
            if (lExpr->common.kind == BINARY_N && lExpr->bin.op == EXPR_LIST_OP) {
                for (ii = 0; ii < vlen; ii++) {
                    if (lExpr) {
                        if (lExpr->common.kind == BINARY_N && lExpr->bin.op == EXPR_LIST_OP) {
                            if (lCheckInitializationData(loc, vType->arr.eltype, lExpr, IsGlobal)) {
                                /* O.K. */
                            } else {
                                return 0;
                            }
                        } else {
                            SemanticError(loc, ERROR___INVALID_INITIALIZATION);
                            return 0;
                        }
                    } else {
                        SemanticError(loc, ERROR___TOO_LITTLE_DATA);
                        return 0;
                    }
                    lExpr = lExpr->bin.right;
                }
                if (lExpr) {
                    SemanticError(loc, ERROR___TOO_MUCH_DATA);
                } else {
                    subop = SUBOP_V(vlen, GetBase(vType));
                    dExpr->bin.left = (expr *) NewUnopSubNode(VECTOR_V_OP, subop, dExpr->bin.left);
                    dExpr->bin.left->un.type = GetStandardType(GetBase(vType), vlen, 0);
                    return 1;
                }
            } else {
                lExpr = lRowOrColumn(loc, lExpr, vType);
                if (IsScalar(lExpr->common.type) && IsMatrix(vType, &vlen, &ii)) {
                    // "float2x2 m = 0"
                    dExpr->bin.left = NewCastOperator(loc, lExpr, GetStandardType(GetBase(vType), vlen, ii));
                    return 1;
                } else if (ConvertType(lExpr, vType, lExpr->common.type, &tExpr, 0, 0)) {
                    dExpr->bin.left = tExpr;
                    return 1;
                } else {
                    SemanticError(loc, ERROR___INCOMPAT_TYPE_INIT);
                    return 0;
                }
            }
        } else {
            SemanticError(loc, ERROR___INVALID_INITIALIZATION);
        }
        return 0;
    case TYPE_CATEGORY_STRUCT:
        // "S s = { e0, e1 };": a local struct, one value (or list) per member, as many as it has
        // (a member struct's item has the next ones in bin.right)
        if (!IsGlobal && dExpr->common.kind == BINARY_N && dExpr->bin.op == EXPR_LIST_OP &&
            lIsBraceList(dExpr->bin.left)) {
            Symbol *lMember = vType->str.members->symbols;

            for (lExpr = dExpr->bin.left; lMember; lMember = lMember->next, lExpr = lExpr->bin.right) {
                if (!lExpr) {
                    SemanticError(loc, ERROR___TOO_LITTLE_DATA);
                    return 0;
                }
                if (!lCheckInitializationData(loc, lMember->type, lExpr, IsGlobal))
                    return 0;
            }
            if (lExpr) {
                SemanticError(loc, ERROR___TOO_MUCH_DATA);
                return 0;
            }
            return 1;
        }
        // "S s = e;" with e of type S, "(S) 0" included: a local struct assigned on declaration
        if (!IsGlobal && dExpr->common.kind == BINARY_N && dExpr->bin.op == EXPR_LIST_OP &&
            dExpr->bin.left &&
            ConvertType(dExpr->bin.left, vType, dExpr->bin.left->common.type, NULL, 0, 0))
            return 1;    // or a struct to an interface it implements
        SemanticError(loc, ERROR___INVALID_INITIALIZATION);
        return 0;
    case TYPE_CATEGORY_FUNCTION:
    case TYPE_CATEGORY_CONNECTOR:
        SemanticError(loc, ERROR___INVALID_INITIALIZATION);
        return 0;
    }
} // lCheckInitializationData

/*
 * lIsSimpleArray() - Is this a one-dimensional array of scalars or vectors?
 *
 */

static int lIsSimpleArray(Type *fType)
{
    Type *eType;
    int len;

    if (!IsArray(fType) || IsVector(fType, &len))
        return 0;
    eType = fType->arr.eltype;
    return IsScalar(eType) || IsVector(eType, &len);
} // lIsSimpleArray

/*
 * lConstantTable() - The elements of an initializer list folded to constants, as a new list;
 *         NULL if one is not constant.
 */

static expr *lConstantTable(expr *fList)
{
    expr *lHead = NULL, *lTail = NULL, *lElem, *lCell;

    for (; fList; fList = fList->bin.right) {
        lElem = ConstantValue(fList->bin.left);
        if (!lElem)
            return NULL;
        lCell = (expr *) NewBinopNode(EXPR_LIST_OP, lElem, NULL);
        if (lTail)
            lTail->bin.right = lCell;
        else
            lHead = lCell;
        lTail = lCell;
    }
    return lHead;
} // lConstantTable

/*
 * lElementAssignments() - "a[0] = e0; a[1] = e1; ..." for an initialized local array.
 *
 */

static stmt *lElementAssignments(SourceLoc *loc, expr *fVar, expr *fList)
{
    stmt *lHead = NULL, *lTail = NULL, *lStmt;
    expr *lVar;
    int ii, len;

    for (ii = 0; fList; fList = fList->bin.right, ii++) {
        lVar = NewIndexOperator(loc, DupExpr(fVar),
                                (expr *) NewIConstNode(ICONST_OP, ii, TYPE_BASE_INT));
        if (IsArray(lVar->common.type) && !IsVector(lVar->common.type, &len) &&
            fList->bin.left->common.kind == UNARY_N && fList->bin.left->un.op == VECTOR_V_OP) {
            // an array of arrays, of matrices: "a[0][0] = e00; ..."
            lStmt = lElementAssignments(loc, lVar, fList->bin.left->un.arg);
        } else {
            lStmt = NewSimpleAssignmentStmt(loc, lVar, fList->bin.left, 1);
        }
        if (!lStmt)
            continue;
        if (lTail)
            lTail->commonst.next = lStmt;
        else
            lHead = lStmt;
        for (lTail = lStmt; lTail->commonst.next; lTail = lTail->commonst.next)
            ;
    }
    return lHead;
} // lElementAssignments

/*
 * lMemberAssignments() - "s.m0 = e0; s.m1 = e1; ..." for a local struct initialized from a list
 *         (checked by lCheckInitializationData), a member struct's own list member by member.
 */
static stmt *lMemberAssignments(SourceLoc *loc, expr *fVar, Type *fType, expr *fList)
{
    stmt *lHead = NULL, *lTail = NULL, *lStmt;
    Symbol *lMember;
    expr *lVar;

    for (lMember = fType->str.members->symbols; lMember && fList;
         lMember = lMember->next, fList = fList->bin.right) {
        lVar = NewMemberSelectorOrSwizzleOrWriteMaskOperator(loc, DupExpr(fVar), lMember->name);
        if (IsStruct(lMember->type) && lIsBraceList(fList->bin.left))
            lStmt = lMemberAssignments(loc, lVar, lMember->type, fList->bin.left);
        else
            lStmt = NewSimpleAssignmentStmt(loc, lVar, fList->bin.left, 1);
        if (!lStmt)
            continue;
        if (lTail)
            lTail->commonst.next = lStmt;
        else
            lHead = lStmt;
        for (lTail = lStmt; lTail->commonst.next; lTail = lTail->commonst.next)
            ;
    }
    return lHead;
} // lMemberAssignments

/*
 * Param_Init_Declarator() - Process a parameter initialization declarator.
 *
 */

decl *Param_Init_Declarator(SourceLoc *loc, Scope *fScope, decl *fDecl, expr *fExpr)
{
    Type *lType;

    if (fDecl) {
        lType = &fDecl->type.type;
        if (IsVoid(lType)) {
            SemanticError(loc, ERROR_S_VOID_TYPE_INVALID,
                          GetAtomString(atable, fDecl->name));
        }
        if (GetCategory(lType) == TYPE_CATEGORY_FUNCTION) {
            SemanticError(loc, ERROR_S_FUN_TYPE_INVALID,
                          GetAtomString(atable, fDecl->name));
        }
        if (fExpr) {
            // A default value: for a uniform of the program it is the uniform's default; for a
            // parameter of another function what a call that leaves it out passes
            // (lAddDefaultArguments).
            if (lCheckInitializationData(loc, lType, fExpr, 0)) {
                fDecl->initexpr = fExpr;
            }
        }
    }
    return fDecl;
} // Param_Init_Declarator

/*
 * Init_Declarator() - Set initial value and/or semantics for this declarator.
 *
 */

stmt *Init_Declarator(SourceLoc *loc, Scope *fScope, decl *fDecl, expr *fExpr)
{
    int category, len, len2, base;
    stmt *lStmt = NULL;
    int IsGlobal, IsStatic, IsUniform, IsParam, DontAssign;
    Symbol *lSymb;
    expr *lExpr, *rExpr;
    Type *lType;

    if (fDecl) {
        lSymb = fDecl->symb;
        if (lSymb && lSymb->kind == VARIABLE_S && IsUnsizedArray(lSymb->type)) {
            if (fExpr)
                lSizeFromList(loc, lSymb, fExpr);
            if (IsUnsizedArray(lSymb->type)) {
                SemanticError(&fDecl->loc, ERROR_S_UNSIZED_ARRAY, GetAtomString(atable, fDecl->name));
                return NULL;
            }
        }
        if (fExpr) {
            if (lSymb->kind != VARIABLE_S) {
                SemanticError(loc, ERROR_S_INIT_NON_VARIABLE,
                            GetAtomString(atable, lSymb->name));
            } else if (fScope->IsStructScope) {
                SemanticError(loc, ERROR_S_INIT_STRUCT_MEMBER,
                            GetAtomString(atable, lSymb->name));
            } else if (lSymb->storageClass == SC_EXTERN) {
                SemanticError(loc, ERROR_S_INIT_EXTERN,
                            GetAtomString(atable, lSymb->name));
            } else {
                lType = lSymb->type;
                IsGlobal = fScope->level <= 1;
                IsStatic = lSymb->storageClass == SC_STATIC;
                IsUniform = GetDomain(lType) == TYPE_DOMAIN_UNIFORM;
                IsParam = lSymb->properties & SYMB_IS_PARAMETER;
                if (IsGlobal && !IsStatic) {
                    DontAssign = 1;
                } else if (IsParam) {
                    DontAssign = 1;
                } else {
                    DontAssign = 0;
                }
                if (lCheckInitializationData(loc, lType, fExpr, IsGlobal)) {
                    category = GetCategory(lType);
                    base = GetBase(lType);
                    switch (category) {
                    default:
                    case TYPE_CATEGORY_NONE:
                        SemanticError(loc, ERROR___INVALID_INITIALIZATION);
                        break;
                    case TYPE_CATEGORY_SCALAR:
                        assert(fExpr->common.kind == BINARY_N && fExpr->bin.op == EXPR_LIST_OP);
                        if ((GetQualifiers(lType) & TYPE_QUALIFIER_CONST) && !IsParam && !IsUniform &&
                            (!IsGlobal || IsStatic)) {
                            // Remember the value, for array sizes and SubstituteConstScalars (a
                            // global const that is not static is a parameter, its value the default)
                            lSymb->details.var.constinit = ConstantValue(fExpr->bin.left);
                            if (lSymb->details.var.constinit)
                                lSymb->properties &= ~SYMB_NEEDS_BINDING;   // not a parameter
                        }
                        if (DontAssign) {
                            lSymb->details.var.init = fExpr;
                        } else {
                            lExpr = (expr *) NewSymbNode(VARIABLE_OP, lSymb);
                            lStmt = NewSimpleAssignmentStmt(loc, lExpr, fExpr->bin.left, 1);
                        }
                        break;
                    case TYPE_CATEGORY_ARRAY:
                        if (IsVector(lType, &len) || IsMatrix(lType, &len, &len2)) {
                            assert(fExpr->common.kind == BINARY_N && fExpr->bin.op == EXPR_LIST_OP);
                            if (DontAssign) {
                                lSymb->details.var.init = fExpr;
                            } else if (IsMatrix(lType, &len, &len2) && fExpr->bin.left &&
                                       fExpr->bin.left->common.kind == UNARY_N &&
                                       fExpr->bin.left->un.op == VECTOR_V_OP) {
                                // A local matrix from a list of rows: "m[0] = row0; ..."
                                lStmt = lElementAssignments(loc, (expr *) NewSymbNode(VARIABLE_OP, lSymb),
                                                            fExpr->bin.left->un.arg);
                            } else {
                                lExpr = (expr *) NewSymbNode(VARIABLE_OP, lSymb);
                                lStmt = NewSimpleAssignmentStmt(loc, lExpr, fExpr->bin.left, 1);
                            }
                        } else if (lIsSimpleArray(lType) && fExpr->bin.left &&
                                   fExpr->bin.left->common.kind == UNARY_N &&
                                   fExpr->bin.left->un.op == VECTOR_V_OP) {
                            // An array of scalars or vectors: { e0, e1, ... }
                            rExpr = fExpr->bin.left->un.arg;
                            if ((GetQualifiers(lType) & TYPE_QUALIFIER_CONST) && !IsParam && !IsUniform &&
                                (!IsGlobal || IsStatic) && (lExpr = lConstantTable(rExpr)) != NULL) {
                                // A table: constant indices fold to its elements, the code
                                // generator places it in constant registers
                                lSymb->details.var.consttable = lExpr;
                                lSymb->properties &= ~SYMB_NEEDS_BINDING;   // not a parameter
                            } else if (DontAssign) {
                                lSymb->details.var.init = fExpr;    // a parameter's default value
                            } else {
                                lStmt = lElementAssignments(loc, (expr *) NewSymbNode(VARIABLE_OP, lSymb), rExpr);
                            }
                        } else if (!DontAssign && fExpr->bin.left && fExpr->bin.left->common.kind == UNARY_N &&
                                   fExpr->bin.left->un.op == VECTOR_V_OP) {
                            // An array of arrays or matrices
                            lStmt = lElementAssignments(loc, (expr *) NewSymbNode(VARIABLE_OP, lSymb),
                                                        fExpr->bin.left->un.arg);
                        } else if (!DontAssign && fExpr->bin.left &&
                                   IsSameUnqualifiedType(lType, fExpr->bin.left->common.type)) {
                            // An array's value: "float a[3] = f(x)"
                            lStmt = NewSimpleAssignmentStmt(loc, (expr *) NewSymbNode(VARIABLE_OP, lSymb),
                                                            fExpr->bin.left, 1);
                        } else {
                            SemanticError(loc, ERROR___ARRAY2_INIT_NOT_DONE);
                        }
                        break;
                    case TYPE_CATEGORY_STRUCT:
                        if (DontAssign) {
                            SemanticError(loc, ERROR___INVALID_INITIALIZATION);
                        } else if (lIsBraceList(fExpr->bin.left)) {
                            lStmt = lMemberAssignments(loc, (expr *) NewSymbNode(VARIABLE_OP, lSymb), lType,
                                                       fExpr->bin.left);
                        } else {
                            lExpr = (expr *) NewSymbNode(VARIABLE_OP, lSymb);
                            lStmt = NewSimpleAssignmentStmt(loc, lExpr, fExpr->bin.left, 1);
                        }
                        break;
                    }
                }
            }
        }
        if (lSymb->kind == FUNCTION_S) {
            lSymb = lSymb->details.fun.params;
            while (lSymb) {
                if (lSymb->kind == VARIABLE_S) {
                    if (lSymb->details.var.semantics)
                        SemanticWarning(loc, WARNING_S_FORWARD_SEMANTICS_IGNORED,
                                        GetAtomString(atable, lSymb->name));
                }
                lSymb = lSymb->next;
            }
        }
    }
    return lStmt;
} // Init_Declarator

/*
 * Declarator() - Process a declarator.
 *
 */

/*
 * SemanticName() - The semantic a name stands for: upper case, as the reference compiler has them,
 *         and without the "_centroid" of a texture coordinate, which the hardware does not tell.
 */

int SemanticName(SourceLoc *loc, int name)
{
    const char *str = GetAtomString(atable, name), *p;
    char buf[256];
    int len;

    for (len = 0; str[len] && len < (int) sizeof(buf) - 1; len++)
        buf[len] = str[len] >= 'a' && str[len] <= 'z' ? str[len] - 'a' + 'A' : str[len];
    buf[len] = 0;
    if (!strncmp(buf, "TEXCOORD", 8)) {
        for (p = buf + 8; *p >= '0' && *p <= '9'; p++)
            ;
        if (!strcmp(p, "_CENTROID"))
            buf[p - buf] = 0;
    }
    return LookUpAddString(atable, buf);
} // SemanticName

/*
 * JoinSemantic() - "state.light" and "[0]", "state.light[0]" and "position" (member 0: an index).
 */

int JoinSemantic(int name, int member, int index)
{
    char buf[256];

    if (member)
        snprintf(buf, sizeof(buf), "%s.%s", GetAtomString(atable, name), GetAtomString(atable, member));
    else
        snprintf(buf, sizeof(buf), "%s[%d]", GetAtomString(atable, name), index);
    return LookUpAddString(atable, buf);
} // JoinSemantic

/*
 * RegisterSemantic() - ": register(c10)", ": register(s1)": the semantics C10 and TEXUNIT1
 * (also "C10", "S1").
 *
 */

int RegisterSemantic(SourceLoc *loc, int reg)
{
    const char *str = GetAtomString(atable, reg), *p;
    char buf[32], c = str[0] | 0x20;

    for (p = str + 1; *p >= '0' && *p <= '9'; p++)
        ;
    if ((c != 'c' && c != 's') || p == str + 1 || *p || p - str > 6) {
        SemanticError(loc, ERROR_S_INVALID_REGISTER, str);
        return 0;
    }
    sprintf(buf, "%s%s", c == 'c' ? "C" : "TEXUNIT", str + 1);
    return LookUpAddString(atable, buf);
} // RegisterSemantic

/*
 * StringAnnotation() - "string UIName = "...";" in an annotation: kept for nothing.
 *
 */

void StringAnnotation(SourceLoc *loc, int type)
{
    if (strcmp(GetAtomString(atable, type), "string"))
        SemanticError(loc, ERROR_S_NOT_A_STRING_TYPE, GetAtomString(atable, type));
} // StringAnnotation

/*
 * Struct methods. A method is a function declared in its struct's type (str.methods), its first
 * parameter "this" (SYMB_IS_THIS) the object it is called on: "l.f(x)" calls it with l and x.
 * Its body is parsed in the global scope, as any function's, a name it does not declare being
 * one of the struct's members first ("c" is "this.c"). Functions are inlined, and the object is
 * used in place of "this" (inline.c): what a method assigns to the members, the object keeps.
 *
 * An interface declares methods only; a struct implements one ("struct A : I") with methods of
 * the same names and parameters. A struct is passed or assigned to an interface as it is, and
 * the calls through the interface reach the struct's methods once inlining has shown which
 * struct it is (ResolveInterfaceCalls in inline.c), as the reference compiler: an interface
 * whose struct is not known at compile time (a uniform one) is an error.
 */

static Type *lStructOf(Type *fType)
{
    if (fType && IsCategory(fType, TYPE_CATEGORY_STRUCT) && fType->str.unqualifiedtype)
        return fType->str.unqualifiedtype;
    return fType;
} // lStructOf

/*
 * MethodDeclarator() - "S::f" in a declarator: the method f of the struct S.
 */

decl *MethodDeclarator(SourceLoc *loc, int tag, int name)
{
    decl *lDecl = NewDeclNode(loc, name, &CurrentDeclTypeSpecs);
    Symbol *lSymb = LookUpSymbol(CurrentScope, tag);

    if (lSymb && IsTypedef(lSymb) && IsCategory(lSymb->type, TYPE_CATEGORY_STRUCT)) {
        lDecl->ofStruct = lStructOf(lSymb->type);
    } else {
        SemanticError(loc, ERROR_S_TAG_IS_NOT_A_STRUCT, GetAtomString(atable, tag));
    }
    return lDecl;
} // MethodDeclarator

/*
 * lDeclareMethod() - Declare a method of a struct: in the struct, or "S::f" outside it.
 */

static void lDeclareMethod(decl *fDecl)
{
    Type *lStruct, *lType;
    TypeList *lThisType;
    Scope *lScope;
    Symbol *lSymb, *lThis;

    lStruct = lStructOf(fDecl->ofStruct ? fDecl->ofStruct : CurrentScope->structType);
    if (!lStruct->str.methods)
        lStruct->str.methods = NewScope();
    lSymb = LookUpLocalSymbol(lStruct->str.methods, fDecl->name);
    if (fDecl->ofStruct && !lSymb) {
        SemanticError(&fDecl->loc, ERROR_SS_NOT_A_MEMBER, GetAtomString(atable, fDecl->name),
                      GetAtomString(atable, lStruct->str.tag));
    }
    lType = GetTypePointer(&fDecl->loc, &fDecl->type);
    lType->properties &= ~TYPE_MISC_ABSTRACT_PARAMS;    // "f()": no parameters
    lThisType = (TypeList *) malloc(sizeof(TypeList));
    lThisType->type = lStruct;
    lThisType->next = lType->fun.paramtypes;
    lType->fun.paramtypes = lThisType;
    lScope = NewScope();
    lThis = AddSymbol(&fDecl->loc, lScope, LookUpAddString(atable, "this"), lStruct, VARIABLE_S);
    lThis->properties |= SYMB_IS_PARAMETER | SYMB_IS_THIS;
    lThis->next = AddFormalParamDecls(lScope, fDecl->params);
    lSymb = DeclareFunc(&fDecl->loc, lStruct->str.methods, lSymb, fDecl->name, lType, lScope, lThis);
    lSymb->properties |= SYMB_IS_METHOD;
    fDecl->symb = lSymb;
} // lDeclareMethod

/*
 * EndMethodDefinition() - After a method defined in its struct: back in the struct's scope.
 */

void EndMethodDefinition(void)
{
    if (lMethodStructScope) {
        CurrentScope = lMethodStructScope;
        lMethodStructScope = NULL;
    }
} // EndMethodDefinition

/*
 * lMethodsTree() - Check that the struct fType implements each method in the symbol tree.
 */

static void lMethodsTree(SourceLoc *loc, Type *fType, Symbol *fSymb)
{
    Symbol *lSymb;

    if (!fSymb)
        return;
    lMethodsTree(loc, fType, fSymb->left);
    for (lSymb = fSymb; lSymb; lSymb = lSymb->details.fun.overload) {
        if (IsFunction(lSymb) && !ImplementingMethod(fType, lSymb)) {
            SemanticError(loc, ERROR_SS_NOT_IMPLEMENTED, GetAtomString(atable, lSymb->name),
                          GetAtomString(atable, fType->str.iface->str.tag));
        }
    }
    lMethodsTree(loc, fType, fSymb->right);
} // lMethodsTree

/*
 * CheckImplements() - A struct that implements an interface has all its methods.
 */

void CheckImplements(SourceLoc *loc, Type *fType)
{
    fType = lStructOf(fType);
    if (fType && IsCategory(fType, TYPE_CATEGORY_STRUCT) && fType->str.iface &&
        fType->str.iface->str.methods)
    {
        lMethodsTree(loc, fType, fType->str.iface->str.methods->symbols);
    }
} // CheckImplements

/*
 * lDefineGlobalVarying() - "in float4 z : TEXCOORD3;", "varying", "out" outside of functions: a
 *         variable the program's functions share, and a parameter of the program with this name
 *         (BuildSemanticStructs), from or to which it is copied.
 */

static Symbol *lDefineGlobalVarying(SourceLoc *loc, decl *fDecl, Type *fType, int semantics)
{
    Symbol *lSymb, *lParam;
    SymbolList **lTail;
    Type *lType;

    lType = DupType(fType);
    lType->properties &= ~(TYPE_DOMAIN_MASK | TYPE_QUALIFIER_INOUT);
    lSymb = DefineVar(loc, CurrentScope, fDecl->name, lType);
    lSymb->storageClass = SC_STATIC;
    lType = DupType(fType);
    lType->properties &= ~TYPE_DOMAIN_MASK;
    lParam = NewSymbol(loc, CurrentScope, fDecl->name, lType, VARIABLE_S);
    lParam->properties |= SYMB_IS_PARAMETER;
    lParam->details.var.semantics = semantics;
    for (lTail = &CurrentScope->varyings; *lTail; lTail = &(*lTail)->next)
        ;
    *lTail = (SymbolList *) malloc(sizeof(SymbolList));
    (*lTail)->symb = lParam;
    (*lTail)->next = NULL;
    return lSymb;
} // lDefineGlobalVarying

/*
 * ImplementingMethod() - The method of the struct fType that has the name and the parameters
 *         of the (interface) method fMethod, or NULL.
 */

Symbol *ImplementingMethod(Type *fType, Symbol *fMethod)
{
    Symbol *lSymb;
    TypeList *a, *b;

    fType = lStructOf(fType);
    if (!fType || !IsCategory(fType, TYPE_CATEGORY_STRUCT) || !fType->str.methods)
        return NULL;
    lSymb = LookUpLocalSymbol(fType->str.methods, fMethod->name);
    for (; lSymb; lSymb = lSymb->details.fun.overload) {
        if (!IsFunction(lSymb) ||
            !IsSameUnqualifiedType(lSymb->type->fun.rettype, fMethod->type->fun.rettype))
            continue;
        a = lSymb->type->fun.paramtypes->next;  // past "this"
        b = fMethod->type->fun.paramtypes->next;
        while (a && b && IsSameUnqualifiedType(a->type, b->type) &&
               GetQualifiers(a->type) == GetQualifiers(b->type))
        {
            a = a->next;
            b = b->next;
        }
        if (!a && !b)
            return lSymb;
    }
    return NULL;
} // ImplementingMethod

decl *Declarator(SourceLoc *loc, decl *fDecl, int semantics)
{
    Symbol *lSymb, *params;
    Scope *lScope;
    Type *lType;

    if (CurrentScope->InFormalParameters) {
        /*
         * Don't add formal parameters to the symbol table until we're
         * sure that we're in a function declaration.
         *
         */
        if (fDecl->type.storageClass != SC_UNKNOWN)
            SemanticError(&fDecl->loc, ERROR_S_STORAGE_NOT_ALLOWED,
                          GetAtomString(atable, fDecl->name));
        fDecl->semantics = semantics;
    } else if (GetCategory(&fDecl->type.type) == TYPE_CATEGORY_FUNCTION &&
               (fDecl->ofStruct || (CurrentScope->IsStructScope && CurrentScope->structType)))
    {
        lDeclareMethod(fDecl);
    } else {
        lSymb = LookUpLocalSymbol(CurrentScope, fDecl->name);
        if (!lSymb && CurrentScope->IsStructScope)
            fDecl->type.type.properties &= ~TYPE_QUALIFIER_INOUT;  // "in float4 p : POSITION;" in a struct: no meaning
        if (!lSymb) {
            lType = GetTypePointer(&fDecl->loc, &fDecl->type);
            if (IsVoid(lType)) {
                SemanticError(&fDecl->loc, ERROR_S_VOID_TYPE_INVALID,
                              GetAtomString(atable, fDecl->name));
            }
            if (fDecl->type.type.properties & TYPE_MISC_TYPEDEF) {
                lSymb = DefineTypedef(loc, CurrentScope, fDecl->name, lType);
                if (semantics)
                    SemanticError(loc, ERROR_S_SEMANTICS_NON_VARIABLE,
                                GetAtomString(atable, fDecl->name));
                if (fDecl->type.storageClass != SC_UNKNOWN)
                    SemanticError(&fDecl->loc, ERROR_S_STORAGE_NOT_ALLOWED_TYPEDEF,
                         GetAtomString(atable, fDecl->name));
            } else {
                if (Cg->functionRank > 0 && CurrentScope->level == 1 &&
                    GetCategory(&fDecl->type.type) != TYPE_CATEGORY_FUNCTION) {
                    SemanticError(&fDecl->loc, ERROR_S_PROFILE_NOT_FUNCTION,
                                  GetAtomString(atable, Cg->declProfile));
                }
                if (CurrentScope->level == 1 && !CurrentScope->IsStructScope &&
                    fDecl->type.storageClass == SC_UNKNOWN &&
                    GetCategory(&fDecl->type.type) != TYPE_CATEGORY_FUNCTION &&
                    (GetQualifiers(&fDecl->type.type) & TYPE_QUALIFIER_INOUT) != TYPE_QUALIFIER_INOUT) {
                    if (GetDomain(&fDecl->type.type) == TYPE_DOMAIN_UNIFORM) {
                        if (!(GetQualifiers(&fDecl->type.type) & TYPE_QUALIFIER_OUT)) {
                            fDecl->type.type.properties &= ~TYPE_QUALIFIER_IN;  // "in uniform float4 k;"
                            lType->properties &= ~TYPE_QUALIFIER_IN;
                        }
                    } else if ((GetQualifiers(&fDecl->type.type) & TYPE_QUALIFIER_INOUT) ||
                               GetDomain(&fDecl->type.type) == TYPE_DOMAIN_VARYING) {
                        fDecl->symb = lDefineGlobalVarying(loc, fDecl, lType, semantics);
                        return fDecl;
                    }
                }
                if (GetQualifiers(&fDecl->type.type) & TYPE_QUALIFIER_INOUT) {
                    SemanticError(&fDecl->loc, ERROR_S_IN_OUT_PARAMS_ONLY,
                                  GetAtomString(atable, fDecl->name));
                }
                if (GetCategory(&fDecl->type.type) == TYPE_CATEGORY_FUNCTION) {
                    lScope = NewScope();
                    params = AddFormalParamDecls(lScope, fDecl->params);
                    lSymb = DeclareFunc(&fDecl->loc, CurrentScope, NULL, fDecl->name, lType, lScope, params);
                    if (semantics && lSymb)
                        lSymb->details.fun.semantics = semantics;	// binds a program's return value
                } else {
                    if (fDecl->type.type.properties & TYPE_MISC_INTERNAL) {
                        SemanticError(&fDecl->loc, ERROR_S_INTERNAL_FOR_FUN,
                                      GetAtomString(atable, fDecl->name));
                    }
                    if (fDecl->type.type.properties & TYPE_MISC_INLINE) {
                        SemanticError(&fDecl->loc, ERROR_S_INLINE_FOR_FUN,
                                      GetAtomString(atable, fDecl->name));
                    }
                    if (IsCategory(lType, TYPE_CATEGORY_ARRAY) && !IsPacked(lType)) {
                        if (!Cg->theHAL->GetCapsBit(CAPS_INDEXED_ARRAYS)) {
                            // XYZZY - This test needs to be moved to later to support multiple profiles
                            SemanticError(&fDecl->loc, ERROR_S_UNPACKED_ARRAY,
                                          GetAtomString(atable, fDecl->name));
                        }
                    }
                    lSymb = DefineVar(loc, CurrentScope, fDecl->name, lType);
                    lSymb->storageClass = fDecl->type.storageClass;
                    if (semantics) {
                        if (CurrentScope->IsStructScope) {
                            CurrentScope->HasSemantics = 1;
                        } else {
                            if (CurrentScope->level > 1) {
                                SemanticError(&fDecl->loc, ERROR_S_NO_LOCAL_SEMANTICS,
                                              GetAtomString(atable, fDecl->name));
                            } else if (fDecl->type.storageClass == SC_STATIC) {
                                SemanticError(&fDecl->loc, ERROR_S_STATIC_CANT_HAVE_SEMANTICS,
                                              GetAtomString(atable, fDecl->name));
#if 000 // RSG -- Not sure if this is true.  Do non-static global variables with semantics have to be declared "uniform"?
                            } else if (GetDomain(&fDecl->type.type) != TYPE_DOMAIN_UNIFORM) {
                                SemanticError(&fDecl->loc, ERROR_S_NON_STATIC_SEM_NOT_UNIFORM,
                                              GetAtomString(atable, fDecl->name));
#endif // RSG
                            }
                        }
                        lSymb->details.var.semantics = semantics;
                    }
                    // level 0: the standard library's uniforms (bound when a program uses them)
                    if (CurrentScope->level <= 1) {
                        if (fDecl->type.storageClass != SC_STATIC &&
                            GetDomain(&fDecl->type.type) != TYPE_DOMAIN_VARYING)
                        {
                            lSymb->properties |= SYMB_NEEDS_BINDING;
                        }
                    }
                    if (CurrentScope->IsStructScope)
                        AddParameter(CurrentScope, lSymb);
                }
            }
        } else {
            if (GetCategory(&fDecl->type.type) == TYPE_CATEGORY_FUNCTION) {
                lType = GetTypePointer(&fDecl->loc, &fDecl->type);
                lScope = NewScope();
                params = AddFormalParamDecls(lScope, fDecl->params);
                lSymb = DeclareFunc(&fDecl->loc, CurrentScope, lSymb, fDecl->name, lType, lScope, params);
                lSymb->storageClass = fDecl->type.storageClass;
                if (semantics)
                    lSymb->details.fun.semantics = semantics;	// binds a program's return value
            } else {
                if (!IsTypeBase(&fDecl->type.type, TYPE_BASE_UNDEFINED_TYPE)) {
                    SemanticError(&fDecl->loc, ERROR_S_NAME_ALREADY_DEFINED,
                                  GetAtomString(atable, fDecl->name));
                }
            }
        }
        fDecl->symb = lSymb;
    }
    return fDecl;
} // Declarator

/*
 * lInsertDimension() - Insert a dimension below dims levels.
 *
 */

 static int lInsertDimension(SourceLoc *loc, dtype *fDtype, int dims, int fnumels, int Packed)
 {
    int lnumels, lproperties;
    Type *lType, *elType;

    if (dims == 0) {
        fDtype->IsDerived = 0;
        lnumels = fnumels;
    } else {
        lType = &fDtype->type;
        if (IsArray(lType)) {
            lnumels = lType->arr.numels;
            lproperties = fDtype->type.arr.properties & TYPE_MISC_MASK;
            //lsize = lType->arr.size;
            elType = lType->arr.eltype;
            fDtype->type = *elType;
            if (!lInsertDimension(loc, fDtype, dims - 1, fnumels, Packed))
                return 0;  // error encountered below
            fDtype->type.arr.properties |= lproperties;
        } else {
            return 0;
        }
    }
    lType = GetTypePointer(loc, fDtype);
    SetTypeCategory(loc, 0, fDtype, TYPE_CATEGORY_ARRAY, 1);
    fDtype->type.arr.eltype = lType;
    fDtype->type.arr.numels = lnumels;
    fDtype->numNewDims = dims + 1;
	if (Packed) {
		fDtype->type.properties |= TYPE_MISC_PACKED;
	} else {
		fDtype->type.properties &= ~TYPE_MISC_PACKED;
	}
    fDtype->IsDerived = 1;
    return 1;
 } // lInsertDimension

/*
 * lSubstituteConstants() - Replace references to const scalars with their values.
 *
 */

static expr *lSubstituteConstants(expr *fExpr, void *arg1, int arg2)
{
    Symbol *lSymb;
    expr *lExpr, *lList;
    int ii;

    if (fExpr->common.kind == SYMB_N && fExpr->sym.op == VARIABLE_OP) {
        lSymb = fExpr->sym.symbol;
        if (lSymb && lSymb->kind == VARIABLE_S && lSymb->details.var.constinit)
            return DupExpr(lSymb->details.var.constinit);
    } else if (fExpr->common.kind == BINARY_N && fExpr->bin.op == ARRAY_INDEX_OP &&
               fExpr->bin.left->common.kind == SYMB_N) {
        // An element of a const table at a constant index:
        lSymb = fExpr->bin.left->sym.symbol;
        if (lSymb && lSymb->kind == VARIABLE_S && lSymb->details.var.consttable) {
            lExpr = FoldConstants(DupExpr(fExpr->bin.right));
            if (lExpr && lExpr->common.kind == CONST_N && IsScalar(lExpr->common.type)) {
                ii = (lExpr->co.op == ICONST_OP || lExpr->co.op == BCONST_OP) ? lExpr->co.val[0].i
                                                                         : (int) lExpr->co.val[0].f;
                for (lList = lSymb->details.var.consttable; lList && ii > 0; ii--)
                    lList = lList->bin.right;
                if (lList && ii == 0)
                    return DupExpr(lList->bin.left);
            }
        }
    }
    return fExpr;
} // lSubstituteConstants

/*
 * lSubstituteInLValue() - Replace const scalars inside the indices of an lvalue, keeping the
 *         variable it writes.
 */

static expr *lSubstituteInLValue(expr *fExpr)
{
    if (!fExpr)
        return fExpr;
    switch (fExpr->common.kind) {
    case UNARY_N:
        fExpr->un.arg = lSubstituteInLValue(fExpr->un.arg);
        break;
    case BINARY_N:
        fExpr->bin.left = lSubstituteInLValue(fExpr->bin.left);
        if (fExpr->bin.op == ARRAY_INDEX_OP)
            fExpr->bin.right = PostApplyToNodes(lSubstituteConstants, fExpr->bin.right, NULL, 0);
        break;
    default:
        break;
    }
    return fExpr;
} // lSubstituteInLValue

/*
 * SubstituteConstScalars() - ApplyToTopExpressions function: replace reads of const scalars
 *         initialized with constants by their values, so later passes see literals.  The
 *         initializing assignment itself keeps its target.
 */

expr *SubstituteConstScalars(expr *fExpr, void *arg1, int arg2)
{
    if (!fExpr)
        return fExpr;
    if (fExpr->common.kind == BINARY_N) {
        switch (fExpr->bin.op) {
        case ASSIGN_OP: case ASSIGN_V_OP: case ASSIGN_GEN_OP: case ASSIGN_MASKED_KV_OP:
        case ASSIGNMINUS_OP: case ASSIGNMOD_OP: case ASSIGNPLUS_OP: case ASSIGNSLASH_OP:
        case ASSIGNSTAR_OP:
            fExpr->bin.left = lSubstituteInLValue(fExpr->bin.left);
            fExpr->bin.right = SubstituteConstScalars(fExpr->bin.right, arg1, arg2);
            return fExpr;
        case COMMA_OP:
            fExpr->bin.left = SubstituteConstScalars(fExpr->bin.left, arg1, arg2);
            fExpr->bin.right = SubstituteConstScalars(fExpr->bin.right, arg1, arg2);
            return fExpr;
        default:
            break;
        }
    } else if (fExpr->common.kind == TRINARY_N) {
        switch (fExpr->tri.op) {
        case ASSIGN_COND_OP: case ASSIGN_COND_V_OP: case ASSIGN_COND_SV_OP: case ASSIGN_COND_GEN_OP:
            fExpr->tri.arg1 = lSubstituteInLValue(fExpr->tri.arg1);
            fExpr->tri.arg2 = SubstituteConstScalars(fExpr->tri.arg2, arg1, arg2);
            fExpr->tri.arg3 = SubstituteConstScalars(fExpr->tri.arg3, arg1, arg2);
            return fExpr;
        default:
            break;
        }
    }
    return PostApplyToNodes(lSubstituteConstants, fExpr, NULL, 0);
} // SubstituteConstScalars

/*
 * ConstantValue() - fExpr folded to a constant node, with const scalars replaced by their values;
 *         NULL if it is not constant.
 *
 * GetConstantInt() - The value of an integral constant expression, which may name const scalars
 *         initialized with constants ("static const int N = 4;").  Returns 0 if it has none.
 */

expr *ConstantValue(expr *fExpr)
{
    expr *lExpr;

    if (!fExpr)
        return NULL;
    lExpr = PostApplyToNodes(lSubstituteConstants, DupExpr(fExpr), NULL, 0);
    lExpr = FoldConstants(lExpr);
    if (!lExpr || lExpr->common.kind != CONST_N)
        return NULL;
    return lExpr;
} // ConstantValue

int GetConstantInt(expr *fExpr, int *fVal)
{
    expr *lExpr;
    int base;

    lExpr = ConstantValue(fExpr);
    if (!lExpr || !IsScalar(lExpr->common.type))
        return 0;
    base = GetBase(lExpr->common.type);
    if (base == TYPE_BASE_FLOAT || base == TYPE_BASE_CFLOAT)
        return 0;
    *fVal = lExpr->co.val[0].i;
    return 1;
} // GetConstantInt

/*
 * ArraySize() - The size in an array declarator: an integral constant expression.
 *
 */

int ArraySize(SourceLoc *loc, expr *fExpr)
{
    int lVal;

    if (!GetConstantInt(fExpr, &lVal) || lVal <= 0) {
        SemanticError(loc, ERROR___ARRAY_SIZE_NOT_CONSTANT);
        return 1;
    }
    return lVal;
} // ArraySize

/*
 * Array_Declarator() - Declare an array of this type.
 *
 */

decl *Array_Declarator(SourceLoc *loc, decl *fDecl, int size, int Empty)
{
    dtype *lDtype;
    Type *lType;
    int dims;

    lDtype = &fDecl->type;
    if (size <= 0 && !Empty) {
        SemanticError(loc, ERROR___DIMENSION_LT_1);
        size = 1;
    }
    if (IsVoid(&lDtype->type))
        SemanticError(loc, ERROR___ARRAY_OF_VOID);
    switch (GetCategory(&lDtype->type)) {
    case TYPE_CATEGORY_SCALAR:
        lType = lDtype->basetype;
        SetTypeCategory(loc, 0, lDtype, TYPE_CATEGORY_ARRAY, 1);
        lDtype->type.arr.eltype = lType;
        lDtype->type.arr.numels = size;
        lDtype->numNewDims = 1;
        break;
    case TYPE_CATEGORY_ARRAY:
        dims = lDtype->numNewDims;
        lInsertDimension(loc, lDtype, dims, size, lDtype->type.properties & TYPE_MISC_PACKED_KW);
        // if (TotalNumberDimensions > MAX_ARRAY_DIMENSIONS)
        //    SemanticError(loc, ERROR_D_EXCEEDS_MAX_DIMS, MAX_ARRAY_DIMENSIONS);
        break;
    case TYPE_CATEGORY_FUNCTION:
        SemanticError(loc, ERROR___ARRAY_OF_FUNS);
        break;
    case TYPE_CATEGORY_STRUCT:
        lType = GetTypePointer(loc, lDtype);
        NewDType(lDtype, lType, TYPE_CATEGORY_ARRAY);
        lDtype->type.co.properties |= lType->co.properties & (TYPE_DOMAIN_MASK | TYPE_QUALIFIER_MASK);
        lDtype->type.arr.eltype = lType;
        lDtype->type.arr.numels = size;
        lDtype->numNewDims = 1;
        break;
    default:
        InternalError(loc, 999, "ArrayDeclarator(): unknown category");
        break;
    }
    lDtype->IsDerived = 1;
    return fDecl;
} // Array_Declarator

/*
 * AddFormalParamDecls() - Add a list of formal parameter declarations to a function
 *         definition's scope.
 */

Symbol *AddFormalParamDecls(Scope *fScope, decl *params)
{
    Symbol *lSymb, *first = NULL, *last;
    Type *lType;

    while (params) {
        lSymb = LookUpLocalSymbol(fScope, params->name);
        if (lSymb) {
            SemanticError(&params->loc, ERROR_S_PARAM_NAME_TWICE,
                          GetAtomString(atable, params->name));
        } else {
            lSymb = AddSymbol(&params->loc, fScope, params->name,
                              GetTypePointer(&params->loc, &params->type), VARIABLE_S);
            lSymb->properties |= SYMB_IS_PARAMETER;
            lSymb->details.var.semantics = params->semantics;
            lSymb->details.var.init = params->initexpr;
            if (first) {
                last->next = lSymb;
            } else {
                first = lSymb;
            }
            last = lSymb;
            lType = lSymb->type;
            if (IsCategory(lType, TYPE_CATEGORY_ARRAY) && !IsPacked(lType)) {
                if (!Cg->theHAL->GetCapsBit(CAPS_INDEXED_ARRAYS)) {
                    SemanticError(&params->loc, ERROR_S_UNPACKED_ARRAY,
                                  GetAtomString(atable, params->name));
                }
            }
        }
        params = params->next;
    }
    return first;
} // AddFormalParamDecls

/*
 * SetFunTypeParams() - Build a list of types and set this function type's abstract parameter types.
 *
 */

decl *SetFunTypeParams(Scope *fScope, decl *func, decl *params, decl *actuals)
{
    TypeList *formals, *prev, *lType;

    fScope->InFormalParameters--;
    formals = prev = NULL;
    while (params) {
        lType = (TypeList *) malloc(sizeof(TypeList));
        lType->next = NULL;
        lType->type = GetTypePointer(&params->loc, &params->type);
        if (formals) {
            prev->next = lType;
        } else {
            formals = lType;
        }
        prev = lType;
        params = params->next;
    }
    if (func && IsCategory(&func->type.type, TYPE_CATEGORY_FUNCTION)) {
        func->type.type.fun.paramtypes = formals;
        func->type.IsDerived = 1;
    }
    if (actuals) {
        func->params = actuals;
    } else {
        if (!CurrentScope->HasVoidParameter)
            func->type.type.properties |= TYPE_MISC_ABSTRACT_PARAMS;
    }
    return func;
} // SetFunTypeParams


/*
 * FunctionDeclHeader()
 *
 */

decl *FunctionDeclHeader(SourceLoc *loc, Scope *fScope, decl *func)
{
    Type *rtnType = GetTypePointer(Cg->tokenLoc, &func->type);

    if (IsUnsizedArray(rtnType))
        SemanticError(loc, ERROR_S_UNSIZED_ARRAY, GetAtomString(atable, func->name));
    NewDType(&func->type, NULL, TYPE_CATEGORY_FUNCTION);
    CurrentScope->InFormalParameters++;
    func->type.type.properties |= rtnType->properties & (TYPE_MISC_INLINE | TYPE_MISC_INTERNAL);
    rtnType->properties &= ~(TYPE_MISC_INLINE | TYPE_MISC_INTERNAL);
    func->type.type.fun.paramtypes = NULL;
    func->type.type.fun.rettype = rtnType;
    func->type.IsDerived = 1;
    return func;
} // FunctionDeclHeader

/*
 * StructHeader() - Process a struct header.
 *
 */

Type *StructHeader(SourceLoc *loc, Scope *fScope, int cType, int tag)
{
    Symbol *lSymb;
    Type *lType;

    if (tag) {
        lSymb = LookUpTag(fScope, tag);
        if (!lSymb) {
            lSymb = AddTag(loc, fScope, tag, TYPE_CATEGORY_STRUCT);
            lSymb->type->str.tag = tag;
            lSymb->type->str.semantics = cType;
            lSymb->type->str.variety = CID_NONE_ID;
        }
        lType = lSymb->type;
        if (!IsCategory(lType, TYPE_CATEGORY_STRUCT)) {
            SemanticError(loc, ERROR_S_TAG_IS_NOT_A_STRUCT, GetAtomString(atable, tag));
            lType = UndefinedType;
        }
    } else {
        lType = NewType(TYPE_CATEGORY_STRUCT, 0);
    }
    return lType;
} // StructOrConnectorHeader

/*
 * ImplementsHeader() - "struct tag : iface", a struct that implements an interface.
 */

Type *ImplementsHeader(SourceLoc *loc, Scope *fScope, int iface, int tag)
{
    Type *lType = StructHeader(loc, fScope, 0, tag);
    Symbol *lSymb = LookUpTag(fScope, iface);

    if (lSymb && IsCategory(lSymb->type, TYPE_CATEGORY_STRUCT) && lSymb->type->str.IsInterface) {
        if (IsCategory(lType, TYPE_CATEGORY_STRUCT))
            lType->str.iface = lStructOf(lSymb->type);
    } else {
        SemanticError(loc, ERROR_SS_NOT_AN_INTERFACE, GetAtomString(atable, tag),
                      GetAtomString(atable, iface));
    }
    return lType;
} // ImplementsHeader

/*
 * InterfaceHeader() - "interface tag".
 */

Type *InterfaceHeader(SourceLoc *loc, Scope *fScope, int tag)
{
    Type *lType = StructHeader(loc, fScope, 0, tag);

    if (IsCategory(lType, TYPE_CATEGORY_STRUCT))
        lType->str.IsInterface = 1;
    return lType;
} // InterfaceHeader

/*
 * DefineVar() - Define a new variable in the current scope.
 *
 */

Symbol *DefineVar(SourceLoc *loc, Scope *fScope, int atom, Type *fType)
{
    Symbol *lSymb;

    lSymb = AddSymbol(loc, fScope, atom, fType, VARIABLE_S);
    return lSymb;
} // DefineVar

/*
 * DefineTypedef() - Define a new type name in the current scope.
 *
 */

Symbol *DefineTypedef(SourceLoc *loc, Scope *fScope, int atom, Type *fType)
{
    return AddSymbol(loc, fScope, atom, fType, TYPEDEF_S);
} // DefineTypedef

/*
 * DeclareFunc() - Declare an identifier as a function in the scope fScope.  If it's already
 *         in the symbol table check the overloading rules to make sure that it either
 *         A) matches a previous declaration exactly, or B) is unambiguously resolvable.
 */

Symbol *DeclareFunc(SourceLoc *loc, Scope *fScope, Symbol *fSymb, int atom, Type *fType,
                    Scope *locals, Symbol *params)
{
    int DiffParamTypes, DiffParamQualifiers, DiffParamCount, DiffReturnType;
    TypeList *oldArgType, *newArgType;
    Symbol *lSymb;
    int index, group, OK;

    if (fSymb) {
        if (GetCategory(fSymb->type) != TYPE_CATEGORY_FUNCTION) {
            SemanticError(loc, ERROR_S_NAME_ALREADY_DEFINED, GetAtomString(atable, atom));
            lSymb = fSymb;
        } else {
            OK = 1;
            lSymb = fSymb;
            while (lSymb) {
                if (GetCategory(fSymb->type) != TYPE_CATEGORY_FUNCTION) {
                    InternalError(loc, ERROR_S_SYMBOL_TYPE_NOT_FUNCTION,
                                  GetAtomString(atable, lSymb->name));
                    return fSymb;
                }
                DiffParamTypes = DiffParamQualifiers = DiffParamCount = DiffReturnType = 0;
                if (!IsSameUnqualifiedType(lSymb->type->fun.rettype, fType->fun.rettype))
                    DiffReturnType = 1;
                oldArgType = lSymb->type->fun.paramtypes;
                newArgType = fType->fun.paramtypes;
                while (newArgType && oldArgType) {
                    if (!IsSameUnqualifiedType(oldArgType->type, newArgType->type)) {
                        DiffParamTypes = 1;
                    } else if (GetQualifiers(oldArgType->type) != GetQualifiers(newArgType->type)) {
                        DiffParamQualifiers = 1;
                    }
                    oldArgType = oldArgType->next;
                    newArgType = newArgType->next;
                }
                if (newArgType || oldArgType)
                    DiffParamCount = 1;
                if (!DiffParamCount && !DiffParamTypes && lSymb->details.fun.rank != Cg->functionRank) {
                    // one of the two is for this profile only
                    if (Cg->functionRank < lSymb->details.fun.rank) {
                        lSymb = NewSymbol(loc, fScope, atom, fType, FUNCTION_S);    // never called
                    } else {
                        lSymb->properties &= ~(SYMB_IS_DEFINED | SYMB_IS_INLINE_FUNCTION);
                        lSymb->details.fun.statements = NULL;
                        lSymb->details.fun.HasOutParams = 0;
                        lSymb->details.fun.rank = Cg->functionRank;
                        lSymb->type = fType;
                    }
                    lSymb->details.fun.params = params;
                    lSymb->details.fun.locals = locals;
                    locals->returnType = GetCategory(fType) == TYPE_CATEGORY_FUNCTION ? fType->fun.rettype : UndefinedType;
                    return lSymb;
                }
                if (!DiffParamCount && !DiffParamTypes) {
                    if (DiffParamQualifiers) {
                        SemanticError(loc, ERROR_S_OVERLOAD_DIFF_ONLY_QUALS,
                                      GetAtomString(atable, atom));
                        OK = 0;
                        break;
                    }
                    if (DiffReturnType) {
                        SemanticError(loc, ERROR_S_OVERLOAD_DIFF_ONLY_RETURN,
                                      GetAtomString(atable, atom));
                        OK = 0;
                        break;
                    }
                    break; // Found the matching function
                }
                lSymb = lSymb->details.fun.overload;
            }
            if (OK) {
                if (DiffParamCount || DiffParamTypes) {
                    lSymb = NewSymbol(loc, fScope, atom, fType, FUNCTION_S);
                    lSymb->details.fun.params = params;
                    lSymb->details.fun.locals = locals;
                    lSymb->details.fun.overload = fSymb->details.fun.overload;
                    fSymb->details.fun.overload = lSymb;
                    if (GetCategory(fType) == TYPE_CATEGORY_FUNCTION) {
                        locals->returnType = fType->fun.rettype;
                    } else {
                        locals->returnType = UndefinedType;
                    }
                } else {
                    if (!(lSymb->properties & SYMB_IS_DEFINED)) {
                        // Overwrite previous definitions if this function is not yet defined.
                        // Prototype parameter names are ignored.
                        lSymb->details.fun.params = params;
                        lSymb->details.fun.locals = locals;
                    } else {
                        // Declarator for a function that's already been defined.  Not an error.
                    }
                }
            } else {
                // Found a function that differs only by qualifiers or return type.  Error arleady issued.
                // lSymb = fSymb;
            }
        }
    } else {
        lSymb = AddSymbol(loc, fScope, atom, fType, FUNCTION_S);
        lSymb->details.fun.params = params;
        lSymb->details.fun.locals = locals;
        if (GetCategory(fType) == TYPE_CATEGORY_FUNCTION) {
            locals->returnType = fType->fun.rettype;
        } else {
            locals->returnType = UndefinedType;
        }
    }
    if (lSymb != fSymb && lSymb->type == fType)
        lSymb->details.fun.rank = Cg->functionRank;
    if (lSymb->type->properties & TYPE_MISC_INTERNAL) {
        index = Cg->theHAL->CheckInternalFunction(lSymb, &group);
        if (index) {
            //
            // lSymb->InternalIndex = index; etc.
            //
            lSymb->properties |= SYMB_IS_DEFINED | SYMB_IS_BUILTIN;
            lSymb->details.fun.group = group;
            lSymb->details.fun.index = index;
        } else {
            SemanticError(loc, ERROR_S_INVALID_INTERNAL_FUNCTION, GetAtomString(atable, atom));
        }
    }

    return lSymb;
} // DeclareFunc

/*
 * DefineFunction() - Set the body of the function "func" to the statements in "body".
 *
 */

void DefineFunction(SourceLoc *loc, Scope *fScope, decl *func, stmt *body)
{
    Symbol *lSymb = func->symb;
    SymbolList *lSymbList;
    Scope *globals;
    Type *lType;

    if (IsFunction(lSymb)) {
        if (body) {
            if (lSymb->properties & SYMB_IS_DEFINED) {
                SemanticError(loc, ERROR_S_FUN_ALREADY_DEFINED,
                              GetAtomString(atable, lSymb->name));
            } else {
                lSymb->properties |= SYMB_IS_DEFINED;
                lSymb->details.fun.statements = body;
                lType = lSymb->type;
                if ((lType->properties & TYPE_MISC_INLINE) ||
                    Cg->theHAL->GetCapsBit(CAPS_INLINE_ALL_FUNCTIONS))
                {
                    lSymb->properties |= SYMB_IS_INLINE_FUNCTION;
                }
            }
            if (!fScope->HasReturnStmt && !IsVoid(fScope->returnType)) {
                SemanticError(loc, ERROR_S_FUNCTION_HAS_NO_RETURN,
                              GetAtomString(atable, lSymb->name));
            }
            if (func->type.type.properties & TYPE_MISC_PROGRAM) {
                globals = fScope->parent;
                if (!globals->programs) {
                    lSymbList = (SymbolList *) malloc(sizeof(SymbolList));
                    lSymbList->next = globals->programs;
                    lSymbList->symb = lSymb;
                    globals->programs = lSymbList;
                } else {
                    SemanticError(loc, ERROR_S_ONE_PROGRAM,
                                  GetAtomString(atable, globals->programs->symb->name));
                }
            }
        } else {
            SemanticError(loc, ERROR_S_NO_STATEMENTS, GetAtomString(atable, func->name));
        }
        if (Cg->options.DumpParseTree) {
            PrintScopeDeclarations();
            PrintFunction(lSymb);
        }
    }
    lMethodThis = NULL;
    lMethodLocals = NULL;
    EndFunctionMessages();
} // DefineFunction

/*
 * GlobalInitStatements()
 *
 */

int GlobalInitStatements(Scope *fScope, stmt *fStmt)
{
    stmt *lStmt;

    if (fStmt) {
        if (fScope->initStmts) {
            lStmt = fScope->initStmts;
            while (lStmt->commonst.next)
                lStmt = lStmt->commonst.next;
            lStmt->commonst.next = fStmt;
        } else {
            fScope->initStmts = fStmt;
        }
    }
    return 1;
} // GlobalInitStatements

/*
 * BasicVariable() - A variable identifier has been encountered.
 *
 */

/*
 * TypedLookup() - "f1tex2D" ... "h4texRECTproj", "x3texCUBE": a texture lookup with its value's
 *         type given, f, h or x (float, half, fixed) and a size: declared on first use as the
 *         lookup's overloads with that return type.  The profile tells whether it has them
 *         (CheckInternalFunction).  Lookups with a level or bias have none.
 */

static Symbol *TypedLookup(SourceLoc *loc, int name)
{
    static const char *const types[3] = { "float", "half", "fixed" };
    const char *str = GetAtomString(atable, name), *t = strchr("fhx", str[0]);
    size_t len = strlen(str);
    Symbol *lSymb, *base = NULL, *elem;
    Scope *lScope;
    Type *lType;

    if (!str[0] || !t || str[1] < '1' || str[1] > '4' || strncmp(str + 2, "tex", 3) ||
        ((str[0] != 'h' || !strncmp(str + 2, "tex1D", 5)) &&       // (as the reference compiler)
         ((len > 3 && !strcmp(str + len - 3, "lod")) || (len > 4 && !strcmp(str + len - 4, "bias")))))
        return NULL;
    for (lScope = CurrentScope; lScope; lScope = lScope->parent) {
        base = LookUpLocalSymbol(lScope, LookUpAddString(atable, str + 2));
        if (base)
            break;
    }
    elem = LookUpSymbol(CurrentScope, LookUpAddString(atable, types[t - "fhx"]));
    if (!base || base->kind != FUNCTION_S || !(base->properties & SYMB_IS_BUILTIN) || !elem ||
        elem->kind != TYPEDEF_S)
        return NULL;    /* a profile without the type */
    for (lSymb = NULL; base; base = base->details.fun.overload) {
        lType = DupType(base->type);
        lType->fun.rettype = GetStandardType(GetBase(elem->type), str[1] == '1' ? 0 : str[1] - '0', 0);
        lSymb = DeclareFunc(loc, lScope, lSymb, name, lType, NewScopeInPool(lScope->pool),
                            base->details.fun.params);
        if (!(lSymb->properties & SYMB_IS_BUILTIN))
            break;      /* not one of the profile's */
    }
    return LookUpLocalSymbol(lScope, name);
} // TypedLookup

/*
 * GlobalVariable() - "::x": the global x, one of the same name nearer or not.
 */

expr *GlobalVariable(SourceLoc *loc, int name)
{
    Symbol *lSymb = LookUpLocalSymbol(GlobalScope, name);

    if (!lSymb) {
        SemanticError(loc, ERROR_S_UNDEFINED_VAR, GetAtomString(atable, name));
        lSymb = DefineVar(loc, CurrentScope, name, UndefinedType);
    }
    return (expr *) NewSymbNode(VARIABLE_OP, lSymb);
} // GlobalVariable

expr *BasicVariable(SourceLoc *loc, int name)
{
    Symbol *lSymb;
    Scope *lScope, *lMembers;
    Type *lStruct;

    if (lMethodThis) {
        // in a method: a name it does not declare is first one of its struct's members
        for (lScope = CurrentScope; lScope; lScope = lScope->parent) {
            if (LookUpLocalSymbol(lScope, name) || lScope == lMethodLocals)
                break;
        }
        if (lScope && !LookUpLocalSymbol(lScope, name)) {
            lStruct = lStructOf(lMethodThis->type);
            lMembers = lStruct->str.members;
            if ((lMembers && LookUpLocalSymbol(lMembers, name)) ||
                (lStruct->str.methods && LookUpLocalSymbol(lStruct->str.methods, name)))
            {
                return NewMemberSelectorOrSwizzleOrWriteMaskOperator(loc,
                                        (expr *) NewSymbNode(VARIABLE_OP, lMethodThis), name);
            }
        }
    }
    lSymb = LookUpSymbol(CurrentScope, name);
    if (!lSymb)
        lSymb = TypedLookup(loc, name);
    if (!lSymb) {
        SemanticError(loc, ERROR_S_UNDEFINED_VAR, GetAtomString(atable, name));
        lSymb = DefineVar(loc, CurrentScope, name, UndefinedType);
    }
    return (expr *) NewSymbNode(VARIABLE_OP, lSymb);
} // BasicVariable

/*
 * IsLValue() - Is this expression an l-value?
 *
 */

int IsLValue(const expr *fExpr)
{
    if (fExpr) {
        return fExpr->common.IsLValue;
    } else {
        return 0;
    }
} // IsLValue

/*
 * IsConst() - Is this expression an l-value?
 *
 */

int IsConst(const expr *fExpr)
{
    if (fExpr) {
        return fExpr->common.IsConst;
    } else {
        return 0;
    }
} // IsConst

/*
 * IsArrayIndex() - Is this expression an array index expression?
 *
 */

int IsArrayIndex(const expr *fExpr)
{
    if (fExpr) {
        return fExpr->common.kind == BINARY_N && fExpr->bin.op == ARRAY_INDEX_OP;
    } else {
        return 0;
    }
} // IsArrayIndex

/*
 * lIsBaseCastValid() - Is it O.K. to cast the base type fromBase to toBase?
 *
 */

static int lIsBaseCastValid(int toBase, int fromBase, int Explicit)
{
    if (toBase == TYPE_BASE_NO_TYPE || fromBase == TYPE_BASE_NO_TYPE)
        return 0;
    if (toBase == TYPE_BASE_VOID || fromBase == TYPE_BASE_VOID)
        return 0;
    if (toBase == fromBase)
        return 1;
    if (Cg->theHAL->IsValidScalarCast(toBase, fromBase, Explicit)) {
        return 1;
    } else {
        return 0;
    }
} // lIsBaseCastValid

/*
 * Shape conversions of Cg 2.0: a scalar is smeared to a vector, a vector is truncated to a
 * shorter vector or to a scalar, a matrix to a smaller matrix (its leading rows and columns).
 * Truncation without an explicit cast gets warning C7011.
 */

static int lShapeOf(Type *fType, int *len, int *len2)
{
    *len = *len2 = 0;
    if (IsScalar(fType))
        return 0;
    if (IsVector(fType, len))
        return 1;
    if (IsMatrix(fType, len, len2))
        return 2;
    return -1;
} // lShapeOf

/*
 * IsShapeConversion() - Is converting fromType to toType one of the shape conversions above?
 *         Base types are not checked.
 */

int IsShapeConversion(Type *toType, Type *fromType)
{
    int fshape, tshape, flen, flen2, tlen, tlen2;

    fshape = lShapeOf(fromType, &flen, &flen2);
    tshape = lShapeOf(toType, &tlen, &tlen2);
    if (fshape == 0 && tshape == 1)
        return tlen <= 4;
    if (fshape == 1 && tshape == 1)
        return tlen < flen && flen <= 4;
    if (fshape == 1 && tshape == 0)
        return flen <= 4;
    if (fshape == 2 && tshape == 2)
        return tlen <= flen && tlen2 <= flen2 && (tlen != flen || tlen2 != flen2);
    return 0;
} // IsShapeConversion

static void lFormatShape(char *name, Type *fType)
{
    int len, len2;

    switch (lShapeOf(fType, &len, &len2)) {
    case 0:
        sprintf(name, "%s", GetBaseTypeNameString(GetBase(fType)));
        break;
    case 1:
        sprintf(name, "%s%d", GetBaseTypeNameString(GetBase(fType)), len);
        break;
    default:
        sprintf(name, "%s%dx%d", GetBaseTypeNameString(GetBase(fType)), len2, len);
        break;
    }
} // lFormatShape

static int lConvertShape(expr *fExpr, Type *toType, Type *fromType, expr **result, int Explicit)
{
    int fshape, tshape, flen, flen2, tlen, tlen2, fbase, tbase, mask, ii;
    char fname[64], tname[64];
    expr *lExpr;

    fshape = lShapeOf(fromType, &flen, &flen2);
    tshape = lShapeOf(toType, &tlen, &tlen2);
    fbase = GetBase(fromType);
    tbase = GetBase(toType);
    if (!lIsBaseCastValid(tbase, fbase, Explicit))
        return 0;
    if (!result)
        return 1;
    if (tshape == 2) {
        // Same registers, fewer of them: the code generator reads it as its operand.
        lExpr = (expr *) NewUnopSubNode(CAST_CM_OP, SUBOP_CM(tlen2, tbase, tlen, fbase), fExpr);
        lExpr->common.type = GetStandardType(tbase, tlen, tlen2);
    } else {
        mask = 0;                               // smear: .xxxx; truncate: .xyz, .xy, .x
        if (fshape == 1) {
            for (ii = 0; ii < tlen; ii++)
                mask |= ii << (ii*2);
        }
        lExpr = (expr *) NewUnopSubNode(SWIZZLE_Z_OP, SUBOP_Z(mask, tlen, flen, fbase), fExpr);
        lExpr->common.type = GetStandardType(fbase, tlen, 0);
        if (tbase != fbase)
            lExpr = CastScalarVectorMatrix(lExpr, fbase, tbase, tlen, 0);
    }
    lExpr->common.HasSideEffects = fExpr->common.HasSideEffects;
    if (!Explicit && fshape != 0) {
        lFormatShape(fname, fromType);
        lFormatShape(tname, toType);
        SemanticWarning(Cg->tokenLoc, WARNING_SS_IMPLICIT_CAST, fname, tname);
    }
    *result = lExpr;
    return 1;
} // lConvertShape

/*
 * lPassesAsArray() - Can an array of type fromType be the argument for a parameter "T x[]" or
 *         "I x[2]", I an interface: one of any size, of elements of the same type, or of structs
 *         that implement the interface? (It is used in the parameter's place: lUsedInPlace.)
 */

static int lPassesAsArray(Type *toType, Type *fromType)
{
    int len, len2, IsOpen;

    if (!IsCategory(toType, TYPE_CATEGORY_ARRAY) || !IsCategory(fromType, TYPE_CATEGORY_ARRAY))
        return 0;
    IsOpen = IsUnsizedArray(toType);
    if (!IsOpen && toType->arr.numels != fromType->arr.numels)
        return 0;
    if (IsVector(fromType, &len) || IsMatrix(fromType, &len, &len2) || IsVector(toType, &len) || IsMatrix(toType, &len, &len2))
        return 0;
    toType = toType->arr.eltype;
    fromType = fromType->arr.eltype;
    if (IsSameUnqualifiedType(toType, fromType))
        return IsOpen;
    if (IsCategory(toType, TYPE_CATEGORY_ARRAY))
        return lPassesAsArray(toType, fromType);
    return IsStruct(toType) && IsStruct(fromType) && toType->str.unqualifiedtype &&
           toType->str.unqualifiedtype->str.IsInterface && fromType->str.unqualifiedtype &&
           fromType->str.unqualifiedtype->str.iface == toType->str.unqualifiedtype;
} // lPassesAsArray

/*
 * ConvertType() - Type cast fExpr from fromType to toType if needed.  Ignore qualifiers.
 *
 * If "result" is NULL just check validity of cast; don't allocate cast operator node.
 *
 */

int ConvertType(expr *fExpr, Type *toType, Type *fromType, expr **result, int IgnorePacked, int Explicit)
{
    int fcategory, tcategory;
    int fbase, tbase;
    Type *feltype, *teltype;
    unary *unnode;
    int ToPacked, FromPacked, tlen, tlen2, flen, flen2;

    ToPacked = (toType->properties & TYPE_MISC_PACKED) != 0;
    FromPacked = (fromType->properties & TYPE_MISC_PACKED) != 0;
    if (IsSameUnqualifiedType(toType, fromType) &&
        ((ToPacked == FromPacked) || IgnorePacked))
    {
        if (result)
            *result = fExpr;
        return 1;
    } else {
        if (lPassesAsArray(toType, fromType)) {
            if (result)
                *result = fExpr;
            return 1;
        }
        if (IsShapeConversion(toType, fromType))
            return lConvertShape(fExpr, toType, fromType, result, Explicit);
        fcategory = GetCategory(fromType);
        tcategory = GetCategory(toType);
        if (fcategory == tcategory) {
            switch (fcategory) {
            case TYPE_CATEGORY_SCALAR:
                fbase = GetBase(fromType);
                tbase = GetBase(toType);
                if (lIsBaseCastValid(tbase, fbase, Explicit)) {
                    if (result && Cg->theHAL->IsTexobjBase(tbase)) {
                        *result = fExpr;        // "sampler" and a kind of it: the same texture
                    } else if (result) {
                        unnode = NewUnopSubNode(CAST_CS_OP, SUBOP_CS(tbase, fbase), fExpr);
                        unnode->type = GetStandardType(tbase, 0, 0);
                        unnode->HasSideEffects = fExpr->common.HasSideEffects;
                        *result = (expr *) unnode;
                    }
                    return 1;
                } else {
                    return 0;
                }
                break;
            case TYPE_CATEGORY_ARRAY:
                if (toType->arr.numels != fromType->arr.numels)
                    return 0;
                if (toType->arr.numels > 4)
                    return 0;
                if (!IgnorePacked && (ToPacked != FromPacked))
                    return 0;
                feltype = fromType->arr.eltype;
                teltype = toType->arr.eltype;
                fcategory = GetCategory(feltype);
                tcategory = GetCategory(teltype);
                if (IsMatrix(toType, &tlen, &tlen2) && IsMatrix(fromType, &flen, &flen2) &&
                    tlen == flen && tlen2 == flen2) {
                    // the same matrix shape of another base: half4x4 -> float4x4
                    fbase = GetBase(fromType);
                    tbase = GetBase(toType);
                    if (!lIsBaseCastValid(tbase, fbase, Explicit))
                        return 0;
                    if (result) {
                        *result = CastScalarVectorMatrix(fExpr, fbase, tbase, tlen, tlen2);
                        (*result)->common.HasSideEffects = fExpr->common.HasSideEffects;
                    }
                    return 1;
                }
                if (tcategory != TYPE_CATEGORY_SCALAR || fcategory != TYPE_CATEGORY_SCALAR)
                    return 0;
                fbase = GetBase(feltype);
                tbase = GetBase(teltype);
                if (lIsBaseCastValid(tbase, fbase, Explicit)) {
                    if (result) {
                        unnode = NewUnopSubNode(CAST_CV_OP, SUBOP_CV(tbase, toType->arr.numels, fbase), fExpr);
                        unnode->type = GetStandardType(tbase, toType->arr.numels, 0);
                        unnode->HasSideEffects = fExpr->common.HasSideEffects;
                        *result = (expr *) unnode;
                    }
                    return 1;
                } else {
                    return 0;
                }
                break;
            case TYPE_CATEGORY_STRUCT:
                // a struct to an interface it implements: the struct's value (its calls are
                // resolved after inlining, ResolveInterfaceCalls)
                if (toType->str.unqualifiedtype && toType->str.unqualifiedtype->str.IsInterface &&
                    fromType->str.unqualifiedtype &&
                    fromType->str.unqualifiedtype->str.iface == toType->str.unqualifiedtype)
                {
                    if (result)
                        *result = fExpr;
                    return 1;
                }
                return 0;
            default:
                return 0;
            }
        } else {
            return 0;
        }
    }
} // ConvertType

/*
 * CastScalarVectorMatrix() - Cast a scalar, vector, or matrix expression.
 *
 * Scalar: len = 0.
 * Vector: len >= 1 and len2 = 0
 * Matrix: len >= 1 and len2 >= 1
 *
 * len = 1 means "float f[1]" not "float f"
 *
 */

expr *CastScalarVectorMatrix(expr *fExpr, int fbase, int tbase, int len, int len2)
{
    int op, subop;
    expr *lExpr;

    if (len == 0) {
        op = CAST_CS_OP;
        subop = SUBOP_CS(tbase, fbase);
    } else if (len2 == 0) {
        op = CAST_CV_OP;
        subop = SUBOP_CV(tbase, len, fbase);
    } else {
        op = CAST_CM_OP;
        subop = SUBOP_CM(len2, tbase, len, fbase);
    }
    lExpr = (expr *) NewUnopSubNode(op, subop, fExpr);
    lExpr->common.type = GetStandardType(tbase, len, len2);
    return lExpr;
} // CastScalarVectorMatrix

/*
 * ConvertNumericOperands() - Convert two scalar, vector, or matrix expressions to the same type
 *         for use in an expression.  Number of dimensions and lengths may differ.
 *
 * Returns: base type of resulting values.
 *
 */

int ConvertNumericOperands(int baseop, expr **lExpr, expr **rexpr, int lbase, int rbase,
                           int llen, int rlen, int llen2, int rlen2)
{
    int nbase;

    nbase = Cg->theHAL->GetBinOpBase(baseop, lbase, rbase, llen, rlen);
    if (nbase != lbase)
        *lExpr = CastScalarVectorMatrix(*lExpr, lbase, nbase, llen, llen2);
    if (nbase != rbase)
        *rexpr = CastScalarVectorMatrix(*rexpr, rbase, nbase, rlen, rlen2);
    return nbase;
} // ConvertNumericOperands

/*
 * lNumericToBoolean() - A number used as a condition means "!= 0" (Cg 2.0), a vector of numbers
 *         each of its elements.
 */

static expr *lNumericToBoolean(SourceLoc *loc, expr *fExpr)
{
    Type *lType = fExpr->common.type;
    int len = 0;

    if ((IsScalar(lType) || (IsVector(lType, &len) && len <= 4)) && !IsBoolean(lType) &&
        Cg->theHAL->IsNumericBase(GetBase(lType)))
        fExpr = NewBinaryComparisonOperator(loc, NE_OP, NE_SY, fExpr,
                                            (expr *) NewIConstNode(ICONST_OP, 0, TYPE_BASE_CINT));
    return fExpr;
} // lNumericToBoolean

/*
 * lBooleanToNumeric() - A Boolean operand of an arithmetic operator is the number 0 or 1: of the
 *         other operand's type if that is a float, half or fixed, else an int, as with the
 *         reference compiler ("(a > b) * v", "(a > b) + (c > d)").
 */

static expr *lBooleanToNumeric(expr *fExpr, int otherbase)
{
    Type *lType = fExpr->common.type;
    int len = 0, base = TYPE_BASE_INT;

    if (GetBase(lType) != TYPE_BASE_BOOLEAN || !(IsScalar(lType) || IsVector(lType, &len)))
        return fExpr;
    if (Cg->theHAL->IsValidRuntimeBase(otherbase))
        base = otherbase;
    ConvertType(fExpr, GetStandardType(base, len, 0), lType, &fExpr, 0, 1);
    return fExpr;
} // lBooleanToNumeric

/*
 * lEqualLengths() - Two vector operands of different lengths: the longer one truncated to the
 *         shorter one's length (Cg 2.0), with the warning of an implicit truncation.
 */

static void lEqualLengths(expr **lExpr, expr **rexpr)
{
    int llen, rlen;
    expr **longer;

    if (!IsVector((*lExpr)->common.type, &llen) || !IsVector((*rexpr)->common.type, &rlen) ||
        llen == rlen || llen > 4 || rlen > 4)
        return;
    longer = llen > rlen ? lExpr : rexpr;
    ConvertType(*longer, GetStandardType(GetBase((*longer)->common.type), llen > rlen ? rlen : llen, 0),
                (*longer)->common.type, longer, 0, 0);
} // lEqualLengths

/*
 * CheckBooleanExpr()
 *
 */

expr *CheckBooleanExpr(SourceLoc *loc, expr *fExpr, int AllowVector)
{
    int len = 0, HasError = 0;
    Type *lType, *leltype;

    fExpr = lNumericToBoolean(loc, fExpr);
    lType = leltype = fExpr->common.type;
    if (IsScalar(lType)) {
        if (!IsBoolean(lType)) {
            SemanticError(loc, ERROR___BOOL_EXPR_EXPECTED);
            HasError = 1;
        }
    } else if (IsVector(lType, &len)) {
        leltype = lType->arr.eltype;
        if (AllowVector) {
            if (len > 4) {
                SemanticError(loc, ERROR___VECTOR_EXPR_LEN_GR_4);
                HasError = 1;
                len = 4;
            }
            if (!IsBoolean(lType)) {
                SemanticError(loc, ERROR___BOOL_EXPR_EXPECTED);
                HasError = 1;
            }
        } else {
            SemanticError(loc, ERROR___SCALAR_BOOL_EXPR_EXPECTED);
            HasError = 1;
        }
    } else {
        SemanticError(loc, ERROR___BOOL_EXPR_EXPECTED);
        HasError = 1;
    }
    if (HasError)
        fExpr->common.type = GetStandardType(TYPE_BASE_BOOLEAN, len, 0);
    return fExpr;
} // CheckBooleanExpr

/*
 * NewUnaryOperator() - See if this is a valid unary operation.  Return a new node with the
 *         proper operator description.
 *
 * Valid operators are:
 *
 *     op      arg1    arg2   result
 *   ------   ------  ------  ------
 *   NEG      scalar  scalar  scalar
 *   NEG_V    vector  vector  vector
 *
 */

expr *NewUnaryOperator(SourceLoc *loc, int fop, int name, expr *fExpr, int IntegralOnly)
{
    int lop, subop = 0, HasError = 0, len = 0;
    int lbase;
    Type *lType, *eltype;
    unary *result = NULL;
    int MustBeBoolean, OK = 0;

    lop = fop;
    MustBeBoolean = fop == BNOT_OP ? 1 : 0;
    if (MustBeBoolean)
        fExpr = lNumericToBoolean(loc, fExpr);
    else
        fExpr = lBooleanToNumeric(fExpr, TYPE_BASE_INT);
    lType = eltype = fExpr->common.type;
    if (IsScalar(lType)) {
        subop = 0;
    } else if (IsVector(lType, &len)) {
        eltype = lType->arr.eltype;
        lop = fop + OFFSET_V_OP;
        subop = SUBOP_V(len, 0);
    } else {
        SemanticError(loc, ERROR_S_INVALID_OPERANDS, GetAtomString(atable, name));
        HasError = 1;
    }
    if (!HasError) {
        if (len > 4) {
            SemanticError(loc, ERROR_S_VECTOR_OPERAND_GR_4, GetAtomString(atable, name));
        } else {
            lbase = GetBase(lType);
            SUBOP_SET_T(subop, lbase);
            if (MustBeBoolean) {
                if (lbase == TYPE_BASE_BOOLEAN) {
                    OK = 1;
                } else {
                    SemanticError(loc, ERROR___BOOL_EXPR_EXPECTED);
                }
            } else {
                if (Cg->theHAL->IsNumericBase(lbase)) {
                    if (IntegralOnly) {
                        if (Cg->theHAL->IsIntegralBase(lbase)) {
                            OK = 1;
                        } else {
                            SemanticError(loc, ERROR_S_OPERANDS_NOT_INTEGRAL, GetAtomString(atable, name));
                        }
                    } else {
                        OK = 1;
                    }
                } else {
                    SemanticError(loc, ERROR_S_OPERANDS_NOT_NUMERIC, GetAtomString(atable, name));
                }
            }
            if (OK) {
                result = NewUnopSubNode(lop, subop, fExpr);
                result->type = GetStandardType(lbase, len, 0);
            }
        }
    }
    if (!result) {
        result = NewUnopSubNode(lop, 0, fExpr);
        result->type = UndefinedType;
    }
    return (expr *) result;
} // NewUnaryOperator

/*
 * NewBinaryOperator() - See if this is a valid binary operation.  Return a new node with the
 *         proper operator description.
 *
 * Valid operators are:
 *
 *     op      arg1    arg2   result
 *   ------   ------  ------  ------
 *   MUL      scalar  scalar  scalar
 *   MUL_V    vector  vector  vector
 *   MUL_SV*  scalar  vector  vector
 *   MUL_VS*  vector  scalar  vector
 *
 *    *only allowed for smearing operators MUL, DIV, ADD, SUB.
 */

static expr *lMatrixRows(SourceLoc *loc, Type *fType, expr *rows);
static int lIsAssignment(expr *fExpr);

/*
 * lMatrixOperator() - "w * M", "A + B", "M / s" (Cg 2.0): the operation row by row, a matrix of
 *         the rows; NULL unless one operand is a matrix and the other a scalar or a matrix of
 *         its shape.
 */

static expr *lMatrixRow(SourceLoc *loc, expr *fExpr, int row)
{
    expr *arg;

    // A matrix built from its rows (__mrows, as lMatrixOperator makes it): that row, not the
    // whole matrix again for each row
    if (fExpr->common.kind == BINARY_N && fExpr->bin.op == FUN_CALL_OP && fExpr->bin.left &&
        fExpr->bin.left->common.kind == SYMB_N && fExpr->bin.left->sym.symbol &&
        !strncmp(GetAtomString(atable, fExpr->bin.left->sym.symbol->name), "__mrows", 7)) {
        for (arg = fExpr->bin.right; arg && row > 0; arg = arg->bin.right, row--)
            ;
        if (arg)
            return arg->bin.left;
    }
    return NewIndexOperator(loc, row ? DupExpr(fExpr) : fExpr,
                            (expr *) NewIConstNode(ICONST_OP, row, TYPE_BASE_INT));
} // lMatrixRow

static expr *lMatrixOperator(SourceLoc *loc, int fop, int name, expr *lExpr, expr *rexpr, int IntegralOnly)
{
    int len, len2, rlen, rlen2, lm, rm, ii;
    expr *list = NULL, *l, *r, *row;
    Type *mType;

    lm = IsMatrix(lExpr->common.type, &len, &len2);
    rm = IsMatrix(rexpr->common.type, &rlen, &rlen2);
    if (!lm && !rm)
        return NULL;
    if (lm && rm ? len != rlen || len2 != rlen2 : !IsScalar(lm ? rexpr->common.type : lExpr->common.type))
        return NULL;
    if (lExpr->common.HasSideEffects || rexpr->common.HasSideEffects)
        return NULL;
    mType = lm ? lExpr->common.type : rexpr->common.type;
    if (!lm)
        IsMatrix(mType, &len, &len2);
    for (ii = 0; ii < len2; ii++) {
        l = lm ? lMatrixRow(loc, lExpr, ii) : ii ? DupExpr(lExpr) : lExpr;
        r = rm ? lMatrixRow(loc, rexpr, ii) : ii ? DupExpr(rexpr) : rexpr;
        row = NewBinaryOperator(loc, fop, name, l, r, IntegralOnly);
        list = ArgumentList(loc, list, row);
    }
    return lMatrixRows(loc, mType, list);
} // lMatrixOperator

expr *NewBinaryOperator(SourceLoc *loc, int fop, int name, expr *lExpr, expr *rexpr, int IntegralOnly)
{
    int lop, subop = 0, HasError = 0, llen = 0, rlen = 0, nlen;
    int lbase, rbase, nbase;
    Type *lType, *rtype, *leltype, *reltype;
    binary *result = NULL;
    int CanSmear;

    lop = fop;
    CanSmear = fop == MUL_OP || fop == DIV_OP || fop == ADD_OP || fop == SUB_OP ? 1 : 0;
    if (CanSmear) {
        expr *m = lMatrixOperator(loc, fop, name, lExpr, rexpr, IntegralOnly);

        if (m)
            return m;
    }
    lEqualLengths(&lExpr, &rexpr);
    lbase = GetBase(lExpr->common.type);
    lExpr = lBooleanToNumeric(lExpr, GetBase(rexpr->common.type));
    rexpr = lBooleanToNumeric(rexpr, lbase);
    if (fop == MOD_OP || fop == AND_OP || fop == OR_OP || fop == XOR_OP || fop == SHL_OP || fop == SHR_OP) {
        // "v % 2", "v & 3": the scalar in every element
        if (IsVector(lExpr->common.type, &llen) && IsScalar(rexpr->common.type))
            ConvertType(rexpr, GetStandardType(GetBase(rexpr->common.type), llen, 0), rexpr->common.type, &rexpr, 0, 1);
        else if (IsVector(rexpr->common.type, &rlen) && IsScalar(lExpr->common.type))
            ConvertType(lExpr, GetStandardType(GetBase(lExpr->common.type), rlen, 0), lExpr->common.type, &lExpr, 0, 1);
    }
    lType = leltype = lExpr->common.type;
    rtype = reltype = rexpr->common.type;
    if (IsScalar(lType)) {
        if (IsScalar(rtype)) {
            subop = 0;
        } else if (IsVector(rtype, &rlen)) {
            if (CanSmear) {
                reltype = rtype->arr.eltype;
                lop = fop + OFFSET_SV_OP;
                subop = SUBOP_SV(rlen, 0);
            } else {
                SemanticError(loc, ERROR_S_SCALAR_OP_VECTOR_INVALID, GetAtomString(atable, name));
                HasError = 1;
            }
        } else {
            SemanticError(loc, ERROR_S_INVALID_OPERANDS, GetAtomString(atable, name));
            HasError = 1;
        }
    } else if (IsVector(lType, &llen)) {
        leltype = lType->arr.eltype;
        if (IsScalar(rtype)) {
            if (CanSmear) {
                lop = fop + OFFSET_VS_OP;
                subop = SUBOP_VS(llen, 0);
            } else {
                SemanticError(loc, ERROR_S_VECTOR_OP_SCALAR_INVALID, GetAtomString(atable, name));
                HasError = 1;
            }
        } else {
            if (IsVector(rtype, &rlen)) {
                reltype = rtype->arr.eltype;
                lop = fop + OFFSET_V_OP;
                subop = SUBOP_VS(llen, 0);
                if (llen != rlen) {
                    SemanticError(loc, ERROR_S_VECTOR_OPERANDS_DIFF_LEN, GetAtomString(atable, name));
                    HasError = 1;
                }
            } else {
                SemanticError(loc, ERROR_S_INVALID_OPERANDS, GetAtomString(atable, name));
                HasError = 1;
            }
        }
    } else {
        SemanticError(loc, ERROR_S_INVALID_OPERANDS, GetAtomString(atable, name));
        HasError = 1;
    }
    if (!HasError) {
        if (llen > 4 || rlen > 4) {
            SemanticError(loc, ERROR_S_VECTOR_OPERAND_GR_4, GetAtomString(atable, name));
        } else {
            lbase = GetBase(lType);
            rbase = GetBase(rtype);
            if (Cg->theHAL->IsNumericBase(lbase) && Cg->theHAL->IsNumericBase(rbase)) {
                nbase = ConvertNumericOperands(fop, &lExpr, &rexpr, lbase, rbase, llen, rlen, 0, 0);
                SUBOP_SET_T(subop, nbase);
                nlen = llen > rlen ? llen : rlen;
                result = NewBinopSubNode(lop, subop, lExpr, rexpr);
                result->type = GetStandardType(nbase, nlen, 0);
                if (IntegralOnly && !Cg->theHAL->IsIntegralBase(nbase)) {
                    SemanticError(loc, ERROR_S_OPERANDS_NOT_INTEGRAL, GetAtomString(atable, name));
                }
            } else {
                SemanticError(loc, ERROR_S_OPERANDS_NOT_NUMERIC, GetAtomString(atable, name));
            }
        }
    }
    if (!result) {
        result = NewBinopSubNode(lop, 0, lExpr, rexpr);
        result->type = UndefinedType;
    }
    return (expr *) result;
} // NewBinaryOperator

/*
 * NewBinaryBooleanOperator() - See if this is a valid binary Boolean operator.  Return a new
 *         node with the proper operator description.
 *
 * Valid operators are:
 *
 *     op      arg1    arg2   result
 *   ------   ------  ------  ------
 *   BAND     scalar  scalar  scalar
 *   BAND_V   vector  vector  vector
 *
 */

expr *NewBinaryBooleanOperator(SourceLoc *loc, int fop, int name, expr *lExpr, expr *rexpr)
{
    int lop, subop = 0, HasError = 0, llen = 0, rlen = 0;
    int lbase, rbase;
    Type *lType, *rtype, *leltype, *reltype;
    binary *result = NULL;

    lop = fop;
    lExpr = lNumericToBoolean(loc, lExpr);
    rexpr = lNumericToBoolean(loc, rexpr);
    lEqualLengths(&lExpr, &rexpr);
    lType = leltype = lExpr->common.type;
    rtype = reltype = rexpr->common.type;
    if (IsScalar(lType)) {
        if (IsScalar(rtype)) {
            subop = SUBOP__(TYPE_BASE_BOOLEAN);
        } else {
            SemanticError(loc, ERROR_S_INVALID_OPERANDS, GetAtomString(atable, name));
            HasError = 1;
        }
    } else if (IsVector(lType, &llen)) {
        leltype = lType->arr.eltype;
        if (IsVector(rtype, &rlen)) {
            reltype = rtype->arr.eltype;
            lop = fop + OFFSET_V_OP;
            subop = SUBOP_V(llen, TYPE_BASE_BOOLEAN);
            if (llen != rlen) {
                SemanticError(loc, ERROR_S_VECTOR_OPERANDS_DIFF_LEN, GetAtomString(atable, name));
                HasError = 1;
            }
        } else {
            SemanticError(loc, ERROR_S_INVALID_OPERANDS, GetAtomString(atable, name));
            HasError = 1;
        }
    } else {
        SemanticError(loc, ERROR_S_INVALID_OPERANDS, GetAtomString(atable, name));
        HasError = 1;
    }
    if (!HasError) {
        if (llen > 4) {
            SemanticError(loc, ERROR_S_VECTOR_OPERAND_GR_4, GetAtomString(atable, name));
        } else {
            lbase = GetBase(lType);
            rbase = GetBase(rtype);
            if (lbase == TYPE_BASE_BOOLEAN && rbase == TYPE_BASE_BOOLEAN) {
                result = NewBinopSubNode(lop, subop, lExpr, rexpr);
                result->type = GetStandardType(TYPE_BASE_BOOLEAN, llen, 0);
            } else {
                SemanticError(loc, ERROR_S_OPERANDS_NOT_BOOLEAN, GetAtomString(atable, name));
            }
        }
    }
    if (!result) {
        result = NewBinopSubNode(lop, 0, lExpr, rexpr);
        result->type = UndefinedType;
    }
    return (expr *) result;
} // NewBinaryBooleanOperator

/*
 * NewBinaryComparisonOperator() - See if this is a valid binary comparison.  Return a new node
 *         with the proper operator description.
 *
 * Valid operators are:
 *
 *    op     arg1    arg2   result
 *   ----   ------  ------  ------
 *   LT     scalar  scalar  scalar
 *   LT_V   vector  vector  vector
 *
 */

expr *NewBinaryComparisonOperator(SourceLoc *loc, int fop, int name, expr *lExpr, expr *rexpr)
{
    int lop, subop = 0, HasError = 0, llen = 0, rlen = 0, nlen = 0;
    int lbase, rbase, nbase;
    Type *lType, *rtype, *leltype, *reltype;
    binary *result = NULL;

    lop = fop;
    lEqualLengths(&lExpr, &rexpr);
    lType = leltype = lExpr->common.type;
    rtype = reltype = rexpr->common.type;
    if (IsScalar(lType)) {
        if (IsScalar(rtype)) {
            subop = 0;
        } else if (IsVector(rtype, &rlen)) {
            reltype = rtype->arr.eltype;
            lop = fop + OFFSET_SV_OP;
            subop = SUBOP_SV(rlen, 0);
        } else {
            SemanticError(loc, ERROR_S_INVALID_OPERANDS, GetAtomString(atable, name));
            HasError = 1;
        }
    } else if (IsVector(lType, &llen)) {
        leltype = lType->arr.eltype;
        if (IsScalar(rtype)) {
            lop = fop + OFFSET_VS_OP;
            subop = SUBOP_VS(llen, 0);
        } else if (IsVector(rtype, &rlen)) {
            reltype = rtype->arr.eltype;
            lop = fop + OFFSET_V_OP;
            subop = SUBOP_V(llen, 0);
            if (llen != rlen) {
                SemanticError(loc, ERROR_S_VECTOR_OPERANDS_DIFF_LEN, GetAtomString(atable, name));
                HasError = 1;
            }
            nlen = llen;
        } else {
            SemanticError(loc, ERROR_S_INVALID_OPERANDS, GetAtomString(atable, name));
            HasError = 1;
        }
    } else {
        SemanticError(loc, ERROR_S_INVALID_OPERANDS, GetAtomString(atable, name));
        HasError = 1;
    }
    if (!HasError) {
        if (nlen > 4) {
            SemanticError(loc, ERROR_S_VECTOR_OPERAND_GR_4, GetAtomString(atable, name));
        } else {
            lbase = GetBase(lType);
            rbase = GetBase(rtype);
            if (Cg->theHAL->IsNumericBase(lbase) && Cg->theHAL->IsNumericBase(rbase)) {
                nbase = ConvertNumericOperands(fop, &lExpr, &rexpr, lbase, rbase, llen, rlen, 0, 0);
                SUBOP_SET_T(subop, nbase);
                nlen = llen > rlen ? llen : rlen;
                result = NewBinopSubNode(lop, subop, lExpr, rexpr);
                result->type = GetStandardType(TYPE_BASE_BOOLEAN, nlen, 0);
            } else if (lbase == TYPE_BASE_BOOLEAN && rbase == TYPE_BASE_BOOLEAN) {
                subop = SUBOP_V(nlen, TYPE_BASE_BOOLEAN);
                result = NewBinopSubNode(lop, subop, lExpr, rexpr);
                result->type = GetStandardType(TYPE_BASE_BOOLEAN, nlen, 0);
            } else {
                SemanticError(loc, ERROR_S_OPERANDS_NOT_NUMERIC, GetAtomString(atable, name));
            }
        }
    }
    if (!result) {
        result = NewBinopSubNode(lop, 0, lExpr, rexpr);
        result->type = UndefinedType;
    }
    return (expr *) result;
} // NewBinaryComparisonOperator

/*
 * lMatrixElementsChoice() - "c ? m : n" of two matrices of one shape: a function's value, that
 *         chooses row by row. *rexpr is then NULL; else lExpr is returned as it is.
 */

static expr *lMakeFunction(SourceLoc *loc, const char *name, Type *fRet, Type **types, int n,
                           expr **args, Symbol **fFun);
static void lEndFunction(SourceLoc *loc, Symbol *fFun, stmt *body, expr *result);

static expr *lMatrixElementsChoice(SourceLoc *loc, expr *bexpr, expr *lExpr, expr **rexpr)
{
    int len, len2, rlen, rlen2, ii, base = GetBase(lExpr->common.type);
    char name[40];
    Type *types[3];
    expr *args[3], *m;
    Symbol *lFun;
    stmt *body = NULL;

    if (!IsMatrix(lExpr->common.type, &len, &len2) || !IsMatrix((*rexpr)->common.type, &rlen, &rlen2) ||
        len != rlen || len2 != rlen2 || !IsScalar(bexpr->common.type) ||
        lExpr->common.HasSideEffects || (*rexpr)->common.HasSideEffects)
        return lExpr;
    base = GetBase(lExpr->common.type);
    if (base != GetBase((*rexpr)->common.type))
        return lExpr;
    types[0] = BooleanType;
    types[1] = types[2] = GetStandardType(base, len, len2);
    sprintf(name, "__choice_%d_%dx%d", base, len2, len);
    m = lMakeFunction(loc, name, types[1], types, 3, args, &lFun);
    if (m) {
        for (ii = 0; ii < len2; ii++)
            body = ConcatStmts(body, NewSimpleAssignmentStmt(loc, NewIndexOperator(loc, DupExpr(m), GenIntConst(ii)),
                       NewConditionalOperator(loc, DupExpr(args[0]),
                                              NewIndexOperator(loc, DupExpr(args[1]), GenIntConst(ii)),
                                              NewIndexOperator(loc, DupExpr(args[2]), GenIntConst(ii))), 1));
        lEndFunction(loc, lFun, body, m);
    }
    m = ArgumentList(loc, ArgumentList(loc, ArgumentList(loc, NULL, bexpr), lExpr), *rexpr);
    *rexpr = NULL;
    return NewFunctionCallOperator(loc, (expr *) NewSymbNode(VARIABLE_OP, lFun), m);
} // lMatrixElementsChoice

/*
 * NewConditionalOperator() - Check the types of the components of a conditional expression.
 *         Return a new node with the proper operator description.
 *
 * Valid forma are:
 *
 *     op       cond    exp1    exp2   result
 *   -------   ------  ------  ------  ------
 *   COND      scalar  scalar  scalar  scalar
 *   COND_SV   scalar  vector  vector  vector
 *   COND_V    vector  vector  vector  vector
 *   COND_GEN  scalar   type    type    type
 */

expr *NewConditionalOperator(SourceLoc *loc, expr *bexpr, expr *lExpr, expr *rexpr)
{
    int lop, subop, blen = 0, llen = 0, rlen = 0, nlen = 0;
    int HasError = 0, LIsNumeric, LIsBoolean, LIsSimple;
    int lbase, rbase, nbase, category;
    Type *btype, *lType, *rtype, *beltype, *leltype, *reltype;
    Type *resulttype = UndefinedType;
    trinary *result = NULL;

    // Type of conditional expression is checked elsewhere.

    lExpr = lMatrixElementsChoice(loc, bexpr, lExpr, &rexpr);
    if (!rexpr)
        return lExpr;
    lop = COND_OP;
    subop = 0;
    // A scalar beside a vector is smeared to the vector's length (Cg 2.0): c ? v : 0
    if (IsScalar(lExpr->common.type) && IsVector(rexpr->common.type, &nlen) && nlen <= 4) {
        ConvertType(lExpr, GetStandardType(GetBase(lExpr->common.type), nlen, 0),
                    lExpr->common.type, &lExpr, 0, 1);
    } else if (IsScalar(rexpr->common.type) && IsVector(lExpr->common.type, &nlen) && nlen <= 4) {
        ConvertType(rexpr, GetStandardType(GetBase(rexpr->common.type), nlen, 0),
                    rexpr->common.type, &rexpr, 0, 1);
    }
    nlen = 0;
    btype = beltype = bexpr->common.type;
    lType = leltype = lExpr->common.type;
    rtype = reltype = rexpr->common.type;
    lbase = GetBase(leltype);
    rbase = GetBase(reltype);
    LIsNumeric = Cg->theHAL->IsNumericBase(lbase) & Cg->theHAL->IsNumericBase(rbase);
    LIsBoolean = (lbase == TYPE_BASE_BOOLEAN) & (rbase == TYPE_BASE_BOOLEAN);
    LIsSimple = LIsNumeric | LIsBoolean;
    if (LIsSimple) {

        // 1) Numeric

        if (IsScalar(btype)) {

            // 1A) Scalar ? Scalar : Scalar

            if (IsScalar(lType)) {
                if (IsScalar(rtype)) {
                    // O.K.
                } else {
                    SemanticError(loc, ERROR___QSTN_SCALAR_3RD_OPND_EXPECTED);
                    HasError = 1;
                }

            // 1B) Scalar ? Vector : Vector

            } else if (IsVector(lType, &llen)) {
                leltype = lType->arr.eltype;
                if (IsVector(rtype, &rlen)) {
                    reltype = rtype->arr.eltype;
                    lbase = GetBase(leltype);
                    rbase = GetBase(reltype);
                    lop = COND_SV_OP;
                    subop = SUBOP_SV(llen, 0);
                } else {
                    SemanticError(loc, ERROR___QSTN_VECTOR_3RD_OPND_EXPECTED);
                    HasError = 1;
                }

            // 1C) Scalar ? Array : Array >>--->> Treat as non-numeric case

            } else {
                LIsSimple = 0; // Check type compatibility later
            }
        } else if (IsVector(btype, &blen)) {

            // 1D) Vector ? Vector : Vector

            if (IsVector(lType, &llen) && IsVector(rtype, &rlen)) {
                lop = COND_V_OP;
                subop = SUBOP_SV(llen, 0);
                leltype = lType->arr.eltype;
                reltype = rtype->arr.eltype;
                lbase = GetBase(leltype);
                rbase = GetBase(reltype);
            } else {
                SemanticError(loc, ERROR___QSTN_VECTOR_23_OPNDS_EXPECTED);
                HasError = 1;
            }
        } else {
            SemanticError(loc, ERROR___QSTN_INVALID_1ST_OPERAND);
            HasError = 1;
        }
    }
    if (!LIsSimple) {

        // 2) Not numeric - must be same type.  Requires scalar condition.

        if (IsScalar(btype)) {
            if (IsSameUnqualifiedType(lType, rtype)) {
                lop = COND_GEN_OP;
                resulttype = lType;
            } else {
                SemanticError(loc, ERROR___QSTN_23_OPNDS_INCOMPAT);
                HasError = 1;
            }
        } else {
            SemanticError(loc, ERROR___QSTN_1ST_OPERAND_NOT_SCALAR);
            HasError = 1;
        }
    }
    if (!HasError) {
        if (LIsSimple) {
            nbase = ConvertNumericOperands(COND_OP, &lExpr, &rexpr, lbase, rbase, llen, rlen, 0, 0);
            if (llen == rlen && (blen == 0 || blen == llen)) {
                SUBOP_SET_T(subop, nbase);
                result = NewTriopSubNode(lop, subop, bexpr, lExpr, rexpr);
                result->type = GetStandardType(nbase, llen, 0);
            } else {
                SemanticError(loc, ERROR_S_VECTOR_OPERANDS_DIFF_LEN, "\"? :\"");
                HasError = 1;
            }
        } else {
            category = GetCategory(lType);
            if ((category == TYPE_CATEGORY_SCALAR ||
                 category == TYPE_CATEGORY_ARRAY ||
                 category == TYPE_CATEGORY_STRUCT) &&
                !IsVoid(lType))
            {
                result = NewTriopSubNode(lop, 0, bexpr, lExpr, rexpr);
                result->type = lType;
            } else {
                SemanticError(loc, ERROR___QSTN_23_OPNDS_INVALID);
                HasError = 1;
            }
        }
    }
    if (!result) {
        result = NewTriopSubNode(lop, 0, bexpr, lExpr, rexpr);
        result->type = UndefinedType;
    }
    return (expr *) result;
} // NewConditionalOperator

/*
 * NewSwizzleOperator() - See if this is a valid swizzle operation.  Return a new node with the
 *         proper operator description.
 *
 */

expr *NewSwizzleOperator(SourceLoc *loc, expr *fExpr, int ident)
{
    int HasError = 0, len = 0, ii, maxi, base, tmask, mask = 0, mlen = 0, LIsLValue;
    Type *ftype, *feltype;
    unary *result = NULL;

    mask = GetSwizzleOrWriteMask(loc, ident, &LIsLValue, &mlen);
    ftype = fExpr->common.type;
    if (IsScalar(ftype)) {
        feltype = ftype;
        maxi = 0;
    } else if (IsVector(ftype, &len)) {
        feltype = ftype->arr.eltype;
        maxi = len - 1;
        if (len > 4) {
            SemanticError(loc, ERROR_S_VECTOR_OPERAND_GR_4, ".");
            HasError = 1;
        }
    } else {
        SemanticError(loc, ERROR_S_OPERANDS_NOT_SCALAR_VECTOR, ".");
        HasError = 1;
    }
    if (!HasError) {
        base = GetBase(feltype);
        tmask = mask;
        for (ii = 0; ii < mlen; ii++) {
            if ((tmask & 0x3) > maxi) {
                SemanticError(loc, ERROR_S_SWIZZLE_MASK_EL_MISSING,
                              GetAtomString(atable, ident));
                HasError = 1;
                break;
            }
            tmask >>= 2;
        }
        if (!HasError) {
            if (mlen == 1)
                mlen = 0; // I.e. scalar, not array[1]
            result = NewUnopSubNode(SWIZZLE_Z_OP, SUBOP_Z(mask, mlen, len, base), fExpr);
            result->type = GetStandardType(base, mlen, 0);
            result->IsLValue = LIsLValue & fExpr->common.IsLValue;
            result->IsConst = result->IsLValue & fExpr->common.IsConst;
        }
    }
    if (!result) {
        result = NewUnopSubNode(SWIZZLE_Z_OP, 0, fExpr);
        result->type = UndefinedType;
    }
    return (expr *) result;
} // NewSwizzleOperator

/*
 * NewMatrixSwizzleOperator() - See if this is a valid matrix swizzle operation.  Return a new
 *         node with the proper operator description.
 */

expr *NewMatrixSwizzleOperator(SourceLoc *loc, expr *fExpr, int ident)
{
    int HasError = 0, len = 0, len2 = 0, ii, maxi, base, tmask, mask = 0, mlen = 0, LIsLValue;
    Type *ftype, *feltype;
    unary *result = NULL;

    mask = GetMatrixSwizzleOrWriteMask(loc, ident, &LIsLValue, &mlen);
    ftype = fExpr->common.type;
    if (IsMatrix(ftype, &len, &len2)) {
        feltype = ftype->arr.eltype;
        maxi = len - 1;
        if (len > 4 || len2 > 4) {
            SemanticError(loc, ERROR_S_MATRIX_OPERAND_GR_4, ".");
            HasError = 1;
        }
    } else {
        SemanticError(loc, ERROR_S_OPERANDS_NOT_MATRIX, ".");
        HasError = 1;
    }
    if (!HasError) {
        base = GetBase(feltype);
        tmask = mask;
        for (ii = 0; ii < mlen; ii++) {
            if ((tmask & 0x3) >= len || ((tmask >> 2) & 0x3) >= len2) {
                SemanticError(loc, ERROR_S_SWIZZLE_MASK_EL_MISSING,
                              GetAtomString(atable, ident));
                HasError = 1;
                break;
            }
            tmask >>= 4;
        }
        if (!HasError) {
            if (mlen == 1)
                mlen = 0; // I.e. scalar, not array[1]
            result = NewUnopSubNode(SWIZMAT_Z_OP, SUBOP_ZM(mask, mlen, len2, len, base), fExpr);
            result->type = GetStandardType(base, mlen, 0);
            result->IsLValue = LIsLValue & fExpr->common.IsLValue;
            result->IsConst = result->IsLValue & fExpr->common.IsConst;
        }
    }
    if (!result) {
        result = NewUnopSubNode(SWIZMAT_Z_OP, 0, fExpr);
        result->type = UndefinedType;
    }
    return (expr *) result;
} // NewMatrixSwizzleOperator

/*
 * NewVectorConstructor() - Construct a vector of length 1 to 4 from the expressions in fExpr.
 *
 */

/*
 * lMatrixRows() - A matrix of type fType from its rows: a call of the standard library's
 *         __mrows(row0, row1, ...), which the inliner builds it with.
 */

/*
 * Functions the compiler writes itself, of forms the standard library does not have (few
 * programs use them, and each would cost every program its parsing): lMakeFunction() declares
 * "fRet name(types[0], ...)", lEndFunction() gives it its statements, "m" its result. NULL if the
 * program has it already (*fFun then).
 */

static expr *lMakeFunction(SourceLoc *loc, const char *name, Type *fRet, Type **types, int n,
                           expr **args, Symbol **fFun)
{
    int atom = LookUpAddString(atable, name), ii;
    Symbol *lSymb, *first = NULL, *last = NULL;
    Scope *lScope;
    Type *funType;
    TypeList *lFormal, **lTail;
    char str[16];

    *fFun = LookUpLocalSymbol(GlobalScope, atom);
    if (*fFun)
        return NULL;
    lScope = NewScope();
    lScope->level = 2;
    funType = NewType(TYPE_CATEGORY_FUNCTION, 0);
    funType->fun.rettype = fRet;
    funType->fun.paramtypes = NULL;
    lTail = &funType->fun.paramtypes;
    for (ii = 0; ii < n; ii++) {
        sprintf(str, "a%d", ii);
        lSymb = AddSymbol(loc, lScope, LookUpAddString(atable, str), types[ii], VARIABLE_S);
        lSymb->properties |= SYMB_IS_PARAMETER;
        if (last)
            last->next = lSymb;
        else
            first = lSymb;
        last = lSymb;
        lFormal = (TypeList *) malloc(sizeof(TypeList));
        lFormal->next = NULL;
        lFormal->type = types[ii];
        *lTail = lFormal;
        lTail = &lFormal->next;
        args[ii] = (expr *) NewSymbNode(VARIABLE_OP, lSymb);
    }
    *fFun = DeclareFunc(loc, GlobalScope, NULL, atom, funType, lScope, first);
    lSymb = AddSymbol(loc, lScope, LookUpAddString(atable, "m"), fRet, VARIABLE_S);
    return (expr *) NewSymbNode(VARIABLE_OP, lSymb);
} // lMakeFunction

static void lEndFunction(SourceLoc *loc, Symbol *fFun, stmt *body, expr *m)
{
    Scope *lScope = fFun->details.fun.locals;

    fFun->details.fun.statements = ConcatStmts(body, (stmt *) NewReturnStmt(loc, lScope, DupExpr(m)));
    fFun->properties |= SYMB_IS_DEFINED | SYMB_IS_INLINE_FUNCTION;
} // lEndFunction

/* "int2x2 f(int2 a0, int2 a1) { int2x2 m; m[0] = a0; m[1] = a1; return m; }", as the standard
   library's __mrows for the other types */

static Symbol *lMatrixRowsFunction(SourceLoc *loc, Type *fType)
{
    int len, len2, ii;
    char name[40];
    Type *types[4];
    expr *args[4], *m;
    stmt *body = NULL;
    Symbol *lFun;

    IsMatrix(fType, &len, &len2);
    for (ii = 0; ii < len2; ii++)
        types[ii] = GetStandardType(GetBase(fType), len, 0);
    sprintf(name, "__mrows_%d_%dx%d", GetBase(fType), len2, len);
    m = lMakeFunction(loc, name, GetStandardType(GetBase(fType), len, len2), types, len2, args, &lFun);
    if (m) {
        for (ii = 0; ii < len2; ii++)
            body = ConcatStmts(body, NewSimpleAssignmentStmt(loc,
                       NewIndexOperator(loc, DupExpr(m), GenIntConst(ii)), args[ii], 1));
        lEndFunction(loc, lFun, body, m);
    }
    return lFun;
} // lMatrixRowsFunction

/* The elements of a matrix of at most four, as a vector: "float4 m = float4(a0[0], a0[1])" */

static expr *lMatrixElements(SourceLoc *loc, expr *fExpr)
{
    int len, len2, ii, base = GetBase(fExpr->common.type);
    char name[40];
    Type *types[1], *vType;
    expr *args[1], *m, *list = NULL;
    Symbol *lFun;

    if (!IsMatrix(fExpr->common.type, &len, &len2) || len * len2 > 4)
        return fExpr;
    types[0] = GetStandardType(base, len, len2);
    vType = GetStandardType(base, len * len2, 0);
    sprintf(name, "__flat_%d_%dx%d", base, len2, len);
    m = lMakeFunction(loc, name, vType, types, 1, args, &lFun);
    if (m) {
        for (ii = 0; ii < len2; ii++)
            list = ExpressionList(loc, list, NewIndexOperator(loc, DupExpr(args[0]), GenIntConst(ii)));
        lEndFunction(loc, lFun, NewSimpleAssignmentStmt(loc, m,
                                    len2 > 1 ? NewVectorConstructor(loc, vType, list) : list->bin.left, 1), m);
    }
    return NewFunctionCallOperator(loc, (expr *) NewSymbNode(VARIABLE_OP, lFun),
                                   ArgumentList(loc, NULL, fExpr));
} // lMatrixElements

/*
 * lIsRowOrColumn() - Is one of them a matrix of one row or column and the other a vector as long?
 */

static int lIsRowOrColumn(Type *toType, Type *fromType)
{
    int len, len2, vlen;

    if ((IsVector(toType, &vlen) && IsMatrix(fromType, &len, &len2)) ||
        (IsVector(fromType, &vlen) && IsMatrix(toType, &len, &len2)))
        return (len == 1 || len2 == 1) && len * len2 == vlen;
    return 0;
} // lIsRowOrColumn

/*
 * lRowOrColumn() - A value for a variable of type vType: a matrix of one row or one column is a
 *         vector for a vector ("float4 c = mul(m, float4x1(v))"), and a vector one for it.
 */

static expr *lRowOrColumn(SourceLoc *loc, expr *fExpr, Type *vType)
{
    int len, len2;

    if (!lIsRowOrColumn(vType, fExpr->common.type))
        return fExpr;
    if (!IsMatrix(vType, &len, &len2))
        return lMatrixElements(loc, fExpr);
    return NewVectorConstructor(loc, GetStandardType(GetBase(vType), len, len2),
                                ExpressionList(loc, NULL, fExpr));
} // lRowOrColumn

/* mul(a, b) of matrices the standard library has no product for, a of as many columns as b has
   rows: "m[0] = a[0][0]*b[0] + a[0][1]*b[1]; ..."; NULL if they are not */

static Symbol *lMatrixProductFunction(SourceLoc *loc, Type *aType, Type *bType)
{
    int n, rows, len, n2, base, ii, k;
    char name[48];
    Type *types[2];
    expr *args[2], *m, *row, *term;
    stmt *body = NULL;
    Symbol *lFun;

    if (!IsMatrix(aType, &n, &rows) || !IsMatrix(bType, &len, &n2) || n != n2 ||
        (rows == n && len == n && n >= 3))
        return NULL;
    base = GetBase(aType) == GetBase(bType) ? GetBase(aType) : TYPE_BASE_FLOAT;
    types[0] = GetStandardType(base, n, rows);
    types[1] = GetStandardType(base, len, n);
    sprintf(name, "__mul_%d_%dx%dx%d", base, rows, n, len);
    m = lMakeFunction(loc, name, GetStandardType(base, len, rows), types, 2, args, &lFun);
    if (m) {
        for (ii = 0; ii < rows; ii++) {
            for (row = NULL, k = 0; k < n; k++) {
                term = NewIndexOperator(loc, DupExpr(args[0]), GenIntConst(ii));
                term = NewIndexOperator(loc, term, GenIntConst(k));
                term = NewBinaryOperator(loc, MUL_OP, '*', term,
                                         NewIndexOperator(loc, DupExpr(args[1]), GenIntConst(k)), 0);
                row = row ? NewBinaryOperator(loc, ADD_OP, '+', row, term, 0) : term;
            }
            body = ConcatStmts(body, NewSimpleAssignmentStmt(loc,
                       NewIndexOperator(loc, DupExpr(m), GenIntConst(ii)), row, 1));
        }
        lEndFunction(loc, lFun, body, m);
    }
    return lFun;
} // lMatrixProductFunction

/*
 * lStructConstructor() - "S(a, b)" (Cg 2.0): a value for each member, of its size.
 */

#define MAX_STRUCT_VALUES 64

static expr *lStructConstructor(SourceLoc *loc, Type *fType, expr *fExpr)
{
    Type *types[MAX_STRUCT_VALUES], *aType;
    expr *args[MAX_STRUCT_VALUES], *m, *lExpr;
    Symbol *lMember, *lFun = NULL;
    stmt *body = NULL;
    char name[512];
    int n = 0, ii, len, alen;

    lExpr = fExpr;
    for (lMember = fType->str.members->symbols; lMember; lMember = lMember->next, n++) {
        if (!lExpr || n == MAX_STRUCT_VALUES) {
            SemanticError(loc, ERROR___TOO_LITTLE_DATA);
            return fExpr;
        }
        types[n] = lMember->type;
        aType = lExpr->bin.left->common.type;
        len = alen = 1;
        IsVector(types[n], &len);
        IsVector(aType, &alen);
        if (len != alen || !ConvertType(lExpr->bin.left, types[n], aType, NULL, 0, 0)) {
            SemanticError(loc, ERROR___INVALID_INITIALIZATION);
            return fExpr;
        }
        lExpr = lExpr->bin.right;
    }
    if (lExpr) {
        SemanticError(loc, ERROR___TOO_MUCH_DATA);
        return fExpr;
    }
    for (ii = 0; ; ii++) {              // (structs of one name in different scopes)
        snprintf(name, sizeof(name), "__make%d_%s", ii, GetAtomString(atable, fType->str.tag));
        m = lMakeFunction(loc, name, fType, types, n, args, &lFun);
        if (m || IsSameUnqualifiedType(lFun->type->fun.rettype, fType))
            break;
    }
    if (m) {
        for (lMember = fType->str.members->symbols, ii = 0; lMember; lMember = lMember->next, ii++)
            body = ConcatStmts(body, NewSimpleAssignmentStmt(loc,
                       NewMemberSelectorOrSwizzleOrWriteMaskOperator(loc, DupExpr(m), lMember->name),
                       args[ii], 1));
        lEndFunction(loc, lFun, body, m);
    }
    for (m = NULL; fExpr; fExpr = fExpr->bin.right)
        m = ArgumentList(loc, m, fExpr->bin.left);
    return NewFunctionCallOperator(loc, (expr *) NewSymbNode(VARIABLE_OP, lFun), m);
} // lStructConstructor

static expr *lMatrixRows(SourceLoc *loc, Type *fType, expr *rows)
{
    Symbol *lSymb;
    expr *lExpr;

    lSymb = LookUpSymbol(NULL, LookUpAddString(atable, "__mrows"));
    while (lSymb && lSymb->kind == FUNCTION_S && !IsSameUnqualifiedType(lSymb->type->fun.rettype, fType))
        lSymb = lSymb->details.fun.overload;
    if (lSymb)
        lExpr = BasicVariable(loc, LookUpAddString(atable, "__mrows"));
    else                // int, bool; double (a type the program does not name left the library's out)
        lExpr = (expr *) NewSymbNode(VARIABLE_OP, lMatrixRowsFunction(loc, fType));
    lExpr = NewFunctionCallOperator(loc, lExpr, rows);
    if (!IsSameUnqualifiedType(lExpr->common.type, fType))
        SemanticError(loc, ERROR___INVALID_TYPE_FUNCTION);
    return lExpr;
} // lMatrixRows

/*
 * lMatrixConstructor() - float3x3(a, b, c, ...): the expressions in fExpr fill the rows in turn,
 *         each exactly; then its rows.  (float2x2) s: s in every element.
 */

static expr *lMatrixConstructor(SourceLoc *loc, Type *fType, expr *fExpr, int smear)
{
    int len, len2, n = 0, rows = 0, base = GetBase(fType), vlen, ii, jj, mask;
    expr *head = fExpr, *lExpr, *next, *list = NULL, *row;
    Type *rowType;

    IsMatrix(fType, &len, &len2);
    rowType = GetStandardType(base, len, 0);
    for (lExpr = fExpr; smear ? rows < len2 : lExpr != NULL; lExpr = next) {
        if (smear) {
            if (!ConvertType(fExpr, rowType, fExpr->common.type, &row, 0, 1) || !row)
                return fExpr;       // (the value of an error)
            if (rows)
                row = DupExpr(row);
            next = NULL;
        } else {
            next = lExpr->bin.right;
            if (!IsVector(lExpr->bin.left->common.type, &vlen))
                vlen = 1;
            if (!n && vlen > len && vlen % len == 0 && rows + vlen / len <= len2) {
                // a vector for several rows: "float2x2(v4)"
                for (ii = 0; ii < vlen; ii += len) {
                    for (mask = jj = 0; jj < len; jj++)
                        mask |= (ii + jj) << (jj * 2);
                    row = (expr *) NewUnopSubNode(SWIZZLE_Z_OP,
                              SUBOP_Z(mask, len, vlen, GetBase(lExpr->bin.left->common.type)),
                              ii ? DupExpr(lExpr->bin.left) : lExpr->bin.left);
                    row->un.type = GetStandardType(GetBase(lExpr->bin.left->common.type), len, 0);
                    if (GetBase(row->common.type) != base)
                        row = CastScalarVectorMatrix(row, GetBase(row->common.type), base, len, 0);
                    list = ArgumentList(loc, list, row);
                    rows++;
                }
                head = next;
                continue;
            }
            if (n + vlen > len || rows == len2) {
                if (rows == len2)
                    SemanticError(loc, ERROR___TOO_MUCH_DATA_TYPE_FUN);
                else
                    SemanticError(loc, ERROR___MATRIX_ROW_FILL);
                return fExpr;
            }
            if ((n += vlen) < len)
                continue;
            lExpr->bin.right = NULL;
            row = NewVectorConstructor(loc, rowType, head);
            if (GetBase(row->common.type) != base)
                row = CastScalarVectorMatrix(row, GetBase(row->common.type), base, len, 0);
            head = next;
            n = 0;
        }
        list = ArgumentList(loc, list, row);
        rows++;
        if (smear && rows == len2)
            break;
    }
    if (n || rows < len2) {
        if (n)
            SemanticError(loc, ERROR___MATRIX_ROW_FILL);
        else
            SemanticError(loc, ERROR___TOO_LITTLE_DATA_TYPE_FUN);
        return fExpr;
    }
    return lMatrixRows(loc, fType, list);
} // lMatrixConstructor

expr *NewVectorConstructor(SourceLoc *loc, Type *fType, expr *fExpr)
{
    int len = 0, HasError = 0, size = 0, lbase, nbase, lNumeric, nNumeric, vlen, vlen2;
    unary *result = NULL;
    expr *lExpr;
    Type *lType, *rType;

    // A matrix of a few elements: those, "float4(m2x2)"
    if (fType && !IsMatrix(fType, &vlen, &vlen2) && !IsStruct(fType)) {
        for (lExpr = fExpr; lExpr; lExpr = lExpr->bin.right) {
            if (lExpr->bin.left && IsMatrix(lExpr->bin.left->common.type, &vlen, &vlen2)) {
                lExpr->bin.left = lMatrixElements(loc, lExpr->bin.left);
                lExpr->common.type = lExpr->bin.left->common.type;
            }
        }
    }
    // A single scalar fills the whole vector (Cg 2.0): float4(1.0)
    if (fType && IsVector(fType, &vlen) && vlen > 1 && fExpr && !fExpr->bin.right &&
        fExpr->bin.left && IsScalar(fExpr->bin.left->common.type) &&
        ConvertType(fExpr->bin.left, fType, fExpr->bin.left->common.type, &lExpr, 0, 1))
    {
        return lExpr;
    }
    // "float(e)" is a scalar, not a vector of one element, which would cut the other operand short
    // ("dot(v, float(2.0))")
    if (fType && IsScalar(fType) && fExpr) {
        if (fExpr->bin.right)
            SemanticError(loc, ERROR___TOO_MUCH_DATA_TYPE_FUN);
        return NewCastOperator(loc, fExpr->bin.left, fType);
    }
    if (fType && IsMatrix(fType, &vlen, &vlen2) && fExpr) {
        if (!fExpr->bin.right && vlen * vlen2 > 1 && IsScalar(fExpr->bin.left->common.type))
            return NewCastOperator(loc, fExpr->bin.left, fType);        // "float4x4(1)"
        return lMatrixConstructor(loc, fType, fExpr, 0);
    }
    if (fType && IsStruct(fType) && fType->str.members && fExpr)
        return lStructConstructor(loc, fType, fExpr);
    if (fType) {
        rType = fType;
        if (IsScalar(fType)) {
            size = 1;
        } else if (IsVector(fType, &vlen)) {
            size = vlen;
        } else if (IsMatrix(fType, &vlen, &vlen2)) {
            size = vlen*vlen2;
        } else {
            SemanticError(loc, ERROR___INVALID_TYPE_FUNCTION);
            rType = UndefinedType;
        }
    } else {
        rType = UndefinedType;
    }
    lExpr = fExpr;
    while (lExpr) {
        vlen = 0;
        lType = lExpr->common.type;
        lbase = GetBase(lType);
        lNumeric = Cg->theHAL->IsNumericBase(lbase);
        if (!lNumeric && lbase != TYPE_BASE_BOOLEAN) {
            SemanticError(loc, ERROR___VECTOR_CONSTR_NOT_NUM_BOOL);
            HasError = 1;
            break;
        }
        if (IsScalar(lType)) {
            vlen = 1;
#if 1 // Unifdefout this to allow things like: "{ vec3, float }"
        } else if (IsVector(lType, &vlen)) {
            /* Nothing to do. */
#endif
        } else {
            SemanticError(loc, ERROR___VECTOR_CONSTR_NOT_SCALAR);
            HasError = 1;
            break;
        }
        if (len == 0) {
            nbase = lbase;
            nNumeric = lNumeric;
        } else if (len + vlen <= 4 || (IsVector(fType, &vlen2) && len < size)) {
            // (more than the vector takes is cut off below)
            if (lNumeric && nNumeric) {
                nbase = Cg->theHAL->GetBinOpBase(VECTOR_V_OP, nbase, lbase, 0, 0);
            } else if (lNumeric) {
                nbase = lbase;          // Booleans beside numbers are 0 or 1
                nNumeric = 1;
            }
        } else {
            SemanticError(loc, ERROR___CONSTRUCTER_VECTOR_LEN_GR_4);
            HasError = 1;
            break;
        }
        len += vlen;
        lExpr = lExpr->bin.right;
    }
    if (size && !HasError && size < len && !IsMatrix(fType, &vlen, &vlen2)) {
        // More elements than the vector has (Cg 2.0, as the reference compiler): the first ones;
        // "float3(v4)" quietly, with a warning when that drops whole arguments or parts of a later one
        int n = 0, keep;
        static const char *swz[] = { "", "x", "xy", "xyz" };

        if (fExpr->bin.right)
            SemanticWarning(loc, WARNING___TOO_MUCH_DATA_TYPE_FUN);
        for (lExpr = fExpr; lExpr; lExpr = lExpr->bin.right) {
            if (!IsVector(lExpr->bin.left->common.type, &vlen))
                vlen = 1;
            if (n + vlen >= size) {
                keep = size - n;
                if (keep < vlen)
                    lExpr->bin.left = NewSwizzleOperator(loc, lExpr->bin.left,
                                                         LookUpAddString(atable, swz[keep]));
                lExpr->bin.right = NULL;
                break;
            }
            n += vlen;
        }
        len = size;
    }
    if (size && !HasError) {
        if (size > len) {
            SemanticError(loc, ERROR___TOO_LITTLE_DATA_TYPE_FUN);
            HasError = 1;
        } else if (size < len) {
            SemanticError(loc, ERROR___TOO_MUCH_DATA_TYPE_FUN);
            HasError = 1;
        }
    }
    // The vector has the type written (Cg, as the reference compiler: float2(h, h) is a float2,
    // not a half2), its elements converted to it
    if (!HasError && fType && size && lIsBaseCastValid(GetBase(fType), nbase, 1))
        nbase = GetBase(fType);
    if (!HasError) {
        lExpr = fExpr;
        while (lExpr) {
            lType = lExpr->common.type;
            lbase = GetBase(lType);
            if (lbase != nbase) {
                // keep the element's length: "float4(half3, half)" converts a half3
                if (!IsVector(lType, &vlen))
                    vlen = 0;
                lExpr->bin.left = CastScalarVectorMatrix(lExpr->bin.left, lbase, nbase, vlen, 0);
            }
            lExpr = lExpr->bin.right;
        }
        // one element of the vector's length: that element, converted ("int4(v)" is "(int4) v")
        if (!fExpr->bin.right && IsVector(fExpr->bin.left->common.type, &vlen) && vlen == len)
            return fExpr->bin.left;
        result = NewUnopSubNode(VECTOR_V_OP, SUBOP_V(len, nbase), fExpr);
        result->type = GetStandardType(nbase, len, 0);
    }
    if (!result) {
        result = NewUnopSubNode(VECTOR_V_OP, 0, fExpr);
        result->type = rType;
    }
    return (expr *) result;
} // NewVectorConstructor

/*
 * lStructCast() - "(S) x" of a scalar that is no constant: x in every member; "(S) t" of another
 *         struct with members of the same types: they one by one. A function's value. NULL for
 *         any other.
 */

static expr *lStructCast(SourceLoc *loc, expr *fExpr, Type *toType)
{
    Type *fType = fExpr->common.type, *types[1];
    expr *args[1], *m, *lExpr;
    Symbol *lMember, *fMember = NULL, *lFun = NULL;
    stmt *body = NULL;
    char name[512];
    int ii;

    if (!toType->str.members || !toType->str.tag || IsSameUnqualifiedType(toType, fType))
        return NULL;
    if (IsStruct(fType) && fType->str.members && fType->str.tag) {
        fMember = fType->str.members->symbols;
        for (lMember = toType->str.members->symbols; lMember && fMember; lMember = lMember->next, fMember = fMember->next) {
            if (!IsSameUnqualifiedType(lMember->type, fMember->type))
                return NULL;
        }
        if (lMember || fMember)
            return NULL;
    } else if (!IsScalar(fType)) {
        return NULL;
    }
    types[0] = fType;
    for (ii = 0; ; ii++) {              // (structs of one name in different scopes)
        if (IsStruct(fType))
            snprintf(name, sizeof(name), "__cast%d_%s_%s", ii, GetAtomString(atable, toType->str.tag),
                     GetAtomString(atable, fType->str.tag));
        else
            snprintf(name, sizeof(name), "__cast%d_%s_%d", ii, GetAtomString(atable, toType->str.tag), GetBase(fType));
        m = lMakeFunction(loc, name, toType, types, 1, args, &lFun);
        if (m || (IsSameUnqualifiedType(lFun->type->fun.rettype, toType) &&
                  IsSameUnqualifiedType(lFun->type->fun.paramtypes->type, fType)))
            break;
    }
    if (m) {
        if (IsStruct(fType))
            fMember = fType->str.members->symbols;
        for (lMember = toType->str.members->symbols; lMember; lMember = lMember->next) {
            if (IsStruct(fType)) {
                lExpr = NewMemberSelectorOrSwizzleOrWriteMaskOperator(loc, DupExpr(args[0]), fMember->name);
                fMember = fMember->next;
            } else {
                lExpr = NewCastOperator(loc, DupExpr(args[0]), lMember->type);
            }
            body = ConcatStmts(body, NewSimpleAssignmentStmt(loc,
                       NewMemberSelectorOrSwizzleOrWriteMaskOperator(loc, DupExpr(m), lMember->name), lExpr, 1));
        }
        lEndFunction(loc, lFun, body, m);
    }
    return NewFunctionCallOperator(loc, (expr *) NewSymbNode(VARIABLE_OP, lFun), ArgumentList(loc, NULL, fExpr));
} // lStructCast

/*
 * NewCastOperator() - Type cast "fExpr" to "ftype" if possible.
 *
 */

expr *NewCastOperator(SourceLoc *loc, expr *fExpr, Type *toType)
{
    expr *lExpr;
    int len, len2, flen, flen2;

    if (IsStruct(toType) && IsScalar(fExpr->common.type) && fExpr->common.kind == CONST_N) {
        // "(S) 0": every member gets the value (Cg 2.0). Struct assignments from it are
        // expanded member by member (AssignStructMembers).
        lExpr = (expr *) NewUnopNode(CAST_CS_OP, fExpr);
        lExpr->common.type = toType;
        return lExpr;
    }
    if (IsStruct(toType) && (lExpr = lStructCast(loc, fExpr, toType)) != NULL)
        return lExpr;
    if (IsMatrix(toType, &len, &len2) && IsScalar(fExpr->common.type))
        return lMatrixConstructor(loc, toType, fExpr, 1);   // "(half2x2) 0"
    if (IsMatrix(toType, &len, &len2) && IsVector(fExpr->common.type, &flen) && flen == len * len2)
        return NewVectorConstructor(loc, toType, ExpressionList(loc, NULL, fExpr));     // "(float2x2) v"
    if (IsMatrix(fExpr->common.type, &flen, &flen2) &&
        (IsScalar(toType) || (IsVector(toType, &len) && len == flen * flen2))) {
        if (IsScalar(toType))   // "(float) m": the first element
            fExpr = NewIndexOperator(loc, NewIndexOperator(loc, fExpr, GenIntConst(0)), GenIntConst(0));
        else                    // "(float4) m" of a float2x2
            fExpr = lMatrixElements(loc, fExpr);
    }
    if (ConvertType(fExpr, toType, fExpr->common.type, &lExpr, 0, 1)) {
        lExpr->common.type = toType;
        return lExpr;
    } else {
        SemanticError(loc, ERROR___INVALID_CAST);
        return fExpr;
    }
} // NewCastOperator

/*
 * lArrayLength() - "x.length": the number of elements, a constant; for a parameter "float x[]"
 *         a variable, whose value each call gives (ExpandInlineFunction). NULL if not known.
 */

static expr *lArrayLength(expr *fExpr)
{
    Symbol *lSymb, *lLength;
    char name[256];

    if (!IsUnsizedArray(fExpr->common.type))
        return (expr *) NewIConstNode(ICONST_OP, fExpr->common.type->arr.numels, TYPE_BASE_INT);
    if (fExpr->common.kind != SYMB_N || fExpr->sym.op != VARIABLE_OP ||
        !((lSymb = fExpr->sym.symbol)->properties & SYMB_IS_PARAMETER))
        return NULL;
    if (!lSymb->details.var.length) {
        snprintf(name, sizeof(name), "%s.length", GetAtomString(atable, lSymb->name));
        lLength = NewSymbol(&lSymb->loc, CurrentScope, LookUpAddString(atable, name), IntType, VARIABLE_S);
        lSymb->details.var.length = lLength;
    }
    return (expr *) NewSymbNode(VARIABLE_OP, lSymb->details.var.length);
} // lArrayLength

/*
 * NewMemberSelectorOrSwizzleOrWriteMaskOperator() - Construct either a struct member
 *         operator,or a swizzle operator, or a writemask operator, depending upon the
 *         type of the expression "fExpr".   I think I'm gonna barf.
 */

expr *NewMemberSelectorOrSwizzleOrWriteMaskOperator(SourceLoc *loc, expr *fExpr, int ident)
{
    Type *lType = fExpr->common.type;
    int len, len2;
    expr *lExpr, *mExpr;
    Symbol *lSymb;

    if (IsCategory(lType, TYPE_CATEGORY_STRUCT)) {
        lSymb = lType->str.members ? LookUpLocalSymbol(lType->str.members, ident) : NULL;
        if (!lSymb && lStructOf(lType)->str.methods &&
            (lSymb = LookUpLocalSymbol(lStructOf(lType)->str.methods, ident)) != NULL)
        {
            // "l.f": the method f, l its object (NewFunctionCallOperator)
            mExpr = (expr *) NewSymbNode(VARIABLE_OP, lSymb);
            lExpr = (expr *) NewBinopNode(MEMBER_SELECTOR_OP, fExpr, mExpr);
            lExpr->common.type = lSymb->type;
        } else if (lSymb) {
            mExpr = (expr *) NewSymbNode(MEMBER_OP, lSymb);
            lExpr = (expr *) NewBinopNode(MEMBER_SELECTOR_OP, fExpr, mExpr);
            lExpr->common.IsLValue = fExpr->common.IsLValue;
            lExpr->common.IsConst = fExpr->common.IsConst;
            lExpr->common.type = lSymb->type;
        } else {
            SemanticError(loc, ERROR_SS_NOT_A_MEMBER,
                          GetAtomString(atable, ident), GetAtomString(atable, lType->str.tag));
            lExpr = fExpr;
        }
    } else if (IsScalar(lType) || IsVector(lType, &len)) {
        lExpr = NewSwizzleOperator(loc, fExpr, ident);
    } else if (IsMatrix(lType, &len, &len2)) {
        lExpr = NewMatrixSwizzleOperator(loc, fExpr, ident);
    } else if (IsCategory(lType, TYPE_CATEGORY_ARRAY) && !strcmp(GetAtomString(atable, ident), "length") &&
               (lExpr = lArrayLength(fExpr)) != NULL) {
        return lExpr;
    } else {
        SemanticError(loc, ERROR_S_LEFT_EXPR_NOT_STRUCT_ARRAY, GetAtomString(atable, ident));
        lExpr = fExpr;
    }
    return lExpr;
} // NewMemberSelectorOrSwizzleOrWriteMaskOperator

/*
 * NewIndexOperator() - Construct an array index operator.
 *
 */

expr *NewIndexOperator(SourceLoc *loc, expr *fExpr, expr *ixexpr)
{
    expr *lExpr;

    if (IsCategory(fExpr->common.type, TYPE_CATEGORY_ARRAY)) {
        ixexpr = lBooleanToNumeric(ixexpr, TYPE_BASE_INT);
        lExpr = (expr *) NewBinopNode(ARRAY_INDEX_OP, fExpr, ixexpr);
        lExpr->common.IsLValue = fExpr->common.IsLValue;
        lExpr->common.IsConst = fExpr->common.IsConst;
        lExpr->common.type = GetElementType(fExpr->common.type);
    } else {
        SemanticError(loc, ERROR___INDEX_OF_NON_ARRAY);
        lExpr = fExpr;
    }
    return lExpr;
} // NewIndexOperator

/*
 * lResolveOverloadedFunction() - Resolve an overloaded function call.
 *
 */

/*
 * lBaseCost() - What converting the base type costs: 0 none, 1 to a type at least as precise
 *         (int to float, float to half when the profile ranks half lower), 2 to a less precise one,
 *         so that "mul(half4x4, float4)" takes the float version. A Boolean is a float first, as
 *         with the reference compiler.
 */

static int lBaseCost(int tbase, int fbase)
{
    if (tbase == fbase)
        return 0;
    if (fbase == TYPE_BASE_BOOLEAN)
        return tbase == TYPE_BASE_FLOAT ? 1 : 2;
    if (tbase == TYPE_BASE_BOOLEAN && (fbase == TYPE_BASE_CFLOAT || fbase == TYPE_BASE_CINT || fbase == TYPE_BASE_INT))
        return 1;
    return Cg->theHAL->GetBinOpBase(ADD_OP, tbase, fbase, 0, 0) == fbase ? 2 : 1;
} // lBaseCost

/*
 * lArgumentCost() - What passing an actual of type fromType to a formal of type toType costs:
 *         0 the same type, 1 a conversion of the base type (2 to a less precise base), 2 a
 *         scalar made a vector, 16 a vector or matrix truncated (it loses data: worse than any
 *         number of promotions), 32 a matrix of one row or column made a vector or back; -1 if
 *         it cannot be passed.
 */

static int lArgumentCost(Type *toType, Type *fromType)
{
    int flen, flen2, tlen, tlen2, cost;

    if (IsSameUnqualifiedType(toType, fromType))
        return 0;
    if (lIsRowOrColumn(toType, fromType) && !(GetQualifiers(toType) & TYPE_QUALIFIER_OUT))
        return 32 + lBaseCost(GetBase(toType), GetBase(fromType));
    if (!ConvertType(NULL, toType, fromType, NULL, 0, 0))
        return -1;
    if (!IsShapeConversion(toType, fromType)) {
        cost = lBaseCost(GetBase(toType), GetBase(fromType));
        return cost ? cost : 1;
    }
    cost = lShapeOf(fromType, &flen, &flen2) == 0 && lShapeOf(toType, &tlen, &tlen2) == 1 ? 2 : 16;
    return cost + lBaseCost(GetBase(toType), GetBase(fromType));
} // lArgumentCost

/*
 * lArgumentRank() - Among overloads of the same cost ("min(0.3, 0.4)" can be any of float, half and
 *         fixed), the one with the lowest sum of these is meant, as measured on the reference
 *         compiler: float comes before bool, half, fixed and int, but an integer is an int first;
 *         each element a vector has more or less than the actual counts two.
 */

static int lArgumentRank(Type *toType, Type *fromType)
{
    static const signed char rank[5][5] = {
        // to float, bool, half, fixed, int; from
        { 0, 12, 14, 16, 18 },    // a constant without a type
        { 8, 14, 16, 18, 0 },    // an integer
        { 0, 0, 3, 5, 7 },      // a bool
        { 0, 6, 8, 10, 12 },    // a float
        { 0, 6, 0, 8, 10 },     // half, fixed
    };
    int tbase = GetBase(toType), fbase = GetBase(fromType), from, to, flen, flen2, tlen, tlen2;

    from = fbase == TYPE_BASE_CFLOAT ? 0 : fbase == TYPE_BASE_CINT || fbase == TYPE_BASE_INT ? 1 :
           fbase == TYPE_BASE_BOOLEAN ? 2 : fbase == TYPE_BASE_FLOAT ? 3 : 4;
    to = tbase == TYPE_BASE_FLOAT ? 0 : tbase == TYPE_BASE_BOOLEAN ? 1 : tbase == TYPE_BASE_HALF ? 2 :
         tbase == TYPE_BASE_FIXED ? 3 : 4;
    if (lShapeOf(fromType, &flen, &flen2) == 2)
        flen *= flen2;
    if (lShapeOf(toType, &tlen, &tlen2) == 2)
        tlen *= tlen2;
    return (tbase == fbase ? 0 : rank[from][to]) + 2 * abs(tlen - flen);
} // lArgumentRank

/*
 * lHasDefaults() - Do the parameters of the function after its first n all have default values?
 */

static int lHasDefaults(Symbol *fSymb, int n)
{
    Symbol *lParam = fSymb->details.fun.params;

    while (lParam && n-- > 0)
        lParam = lParam->next;
    if (!lParam)
        return 0;
    for (; lParam; lParam = lParam->next) {
        if (!lParam->details.var.init || (GetQualifiers(lParam->type) & TYPE_QUALIFIER_OUT))
            return 0;
    }
    return 1;
} // lHasDefaults

/*
 * lAddDefaultArguments() - The arguments a call leaves out: their parameters' default values.
 */

static expr *lAddDefaultArguments(SourceLoc *loc, Symbol *fSymb, expr *actuals)
{
    Symbol *lParam;
    expr *lActual;
    int n = 0;

    for (lActual = actuals; lActual; lActual = lActual->bin.right)
        n++;
    if (!lHasDefaults(fSymb, n))
        return actuals;
    for (lParam = fSymb->details.fun.params; n > 0; n--)
        lParam = lParam->next;
    for (; lParam; lParam = lParam->next)
        actuals = ArgumentList(loc, actuals, DupExpr(lParam->details.var.init->bin.left));
    return actuals;
} // lAddDefaultArguments

/*
 * lIntCost() - What making an argument, the paramno-th, an int costs in addition where another
 *         version of the function takes it as a float: a real number loses what it is there for
 *         ("clamp(i, 1, 2.5)" means the float version, however many arguments are ints), a Boolean
 *         is an int as readily as a float.
 */

static int lIntCost(Symbol *fSymb, int paramno, Type *toType, Type *fromType)
{
    int fbase = GetBase(fromType), ii;
    TypeList *lFormals;

    if (GetBase(toType) != TYPE_BASE_INT || fbase == TYPE_BASE_INT || fbase == TYPE_BASE_CINT)
        return 0;
    for (; fSymb; fSymb = fSymb->details.fun.overload) {
        lFormals = fSymb->type->fun.paramtypes;
        for (ii = 0; lFormals && ii < paramno; ii++)
            lFormals = lFormals->next;
        if (lFormals && GetBase(lFormals->type) == TYPE_BASE_FLOAT)
            return fbase == TYPE_BASE_BOOLEAN ? -1 : 8;
    }
    return 0;
} // lIntCost

/*
 * lCheapestOverload() - The overload all actuals can be passed to at the lowest total cost, if
 *         one is cheaper than all others or, at the same cost, ranks before them; NULL if none is.
 */

static Symbol *lCheapestOverload(Symbol *fSymb, expr *actuals)
{
    Symbol *lSymb, *lBest = NULL;
    TypeList *lFormals;
    expr *lActual;
    int cost, c, best = -1, ties = 0, n, defaults, bestDefaults = 0, rank, bestRank = 0;

    for (lSymb = fSymb; lSymb; lSymb = lSymb->details.fun.overload) {
        cost = rank = 0;
        n = 0;
        lFormals = lSymb->type->fun.paramtypes;
        for (lActual = actuals; lActual && cost >= 0; lActual = lActual->bin.right, n++) {
            if (!lFormals) {
                cost = -1;
                break;
            }
            c = lArgumentCost(lFormals->type, lActual->common.type);
            cost = c < 0 ? -1 : cost + c;
            if (c >= 0) {
                cost += lIntCost(fSymb, n, lFormals->type, lActual->common.type);
                rank += lArgumentRank(lFormals->type, lActual->common.type);
            }
            lFormals = lFormals->next;
        }
        defaults = lFormals != NULL;    // at the same cost, one that needs no default values
        if (cost < 0 || (defaults && !lHasDefaults(lSymb, n)))
            continue;
        if (best < 0 || cost < best || (cost == best && (defaults < bestDefaults ||
                                                         (defaults == bestDefaults && rank < bestRank)))) {
            best = cost;
            bestDefaults = defaults;
            bestRank = rank;
            lBest = lSymb;
            ties = 0;
        } else if (cost == best && defaults == bestDefaults && rank == bestRank) {
            ties++;
        }
    }
    return ties ? NULL : lBest;
} // lCheapestOverload

Symbol *lResolveOverloadedFunction(SourceLoc *loc, Symbol *fSymb, expr *actuals)
{
    const int NO_MATCH = 0;
    const int EXACT_MATCH = 1;
    const int VALID_MATCH = 2;
    const int SHAPE_MATCH = 3;  // needs a shape conversion: worse than any other valid match
    int paramno, numexact, numvalid, numshape, ii;
    Symbol *lSymb, *lExact, *lValid, *lShape;
    TypeList *lFormals;

    // Weigh all arguments together: "min(0.5, v)" with a float4 v is min(float4, float4), not
    // min(float, float) with v truncated. Ties are left to the argument by argument rules below.
    if ((lSymb = lCheapestOverload(fSymb, actuals)) != NULL)
        return lSymb;
    lSymb = fSymb;
    while (lSymb) {
        lSymb->details.fun.flags = EXACT_MATCH;
        lSymb = lSymb->details.fun.overload;
    }
    paramno = 0;
    while (actuals) {
        numexact = numvalid = numshape = 0;
        lExact = lValid = lShape = fSymb;
        lSymb = fSymb;
        while (lSymb) {
            if (lSymb->details.fun.flags) {
                lFormals = lSymb->type->fun.paramtypes;
                for (ii = 0; ii < paramno; ii++) {
                    if (lFormals) {
                        lFormals = lFormals->next;
                    } else {
                        // Ran out of formals -- kick it out.
                        lSymb->details.fun.flags = NO_MATCH;
                    }
                }
                if (lFormals) {
                    if (IsSameUnqualifiedType(lFormals->type, actuals->common.type)) {
                        lSymb->details.fun.flags = EXACT_MATCH;
                        lExact = lSymb;
                        numexact++;
                    } else {
                        if (ConvertType(NULL, lFormals->type, actuals->common.type, NULL, 0, 0)) {
                            if (IsShapeConversion(lFormals->type, actuals->common.type)) {
                                lSymb->details.fun.flags = SHAPE_MATCH;
                                lShape = lSymb;
                                numshape++;
                            } else {
                                lSymb->details.fun.flags = VALID_MATCH;
                                lValid = lSymb;
                                numvalid++;
                            }
                        } else {
                            lSymb->details.fun.flags = NO_MATCH;
                        }
                    }
                } else {
                    lSymb->details.fun.flags = NO_MATCH;
                }
            }
            lSymb = lSymb->details.fun.overload;
        }
        if (numexact == 1)
            return lExact;
        if (numvalid == 1)
            return lValid;
        if (numexact == 0 && numvalid == 0 && numshape == 1)
            return lShape;
        if (numshape > 0 && (numexact > 0 || numvalid > 0)) {
            // Disqualify matches that need a shape conversion:
            lSymb = fSymb;
            while (lSymb) {
                if (lSymb->details.fun.flags == SHAPE_MATCH)
                    lSymb->details.fun.flags = NO_MATCH;
                lSymb = lSymb->details.fun.overload;
            }
            numshape = 0;
        }
        numvalid += numshape;
        if (numexact > 0) {
            if (numvalid > 0) {
                // Disqualify non-exact matches:
                lSymb = fSymb;
                while (lSymb) {
                    if (lSymb->details.fun.flags == VALID_MATCH)
                        lSymb->details.fun.flags = NO_MATCH;
                    lSymb = lSymb->details.fun.overload;
                }
            }
        } else {
            if (numvalid == 0) {
                // Nothing matches.
                break;
            }
        }
        actuals = actuals->bin.right;
        paramno++;
    }
    // If multiple matches still present check number of args:
    if (numexact > 0 || numvalid > 0) {
        numvalid = 0;
        lSymb = lValid = fSymb;
        while (lSymb) {
            if (lSymb->details.fun.flags) {
                lFormals = lSymb->type->fun.paramtypes;
                for (ii = 0; ii < paramno; ii++) {
                    if (lFormals) {
                        lFormals = lFormals->next;
                    } else {
                        // Ran out of formals -- shouldn't happen.
                        assert(0);
                    }
                }
                if (lFormals && !lHasDefaults(lSymb, paramno)) {
                    lSymb->details.fun.flags = NO_MATCH;
                } else {
                    numvalid++;
                    lValid = lSymb;
                }
            }
            lSymb = lSymb->details.fun.overload;
        }
        if (numvalid == 1)
            return lValid;
    }
    if (numvalid > 0) {
        SemanticError(loc, ERROR_S_AMBIGUOUS_FUN_REFERENCE, GetAtomString(atable, fSymb->name));
    } else {
        SemanticError(loc, ERROR_S_NO_COMPAT_OVERLOADED_FUN, GetAtomString(atable, fSymb->name));
    }
#if 1 // Detailed error messages - requires printing of types
    lSymb = fSymb;
    numvalid = 0;
    while (lSymb) {
        if (lSymb->details.fun.flags) {
            fprintf(CgMessageFile(), "    #%d: ", ++numvalid);
            PrintType(lSymb->type->fun.rettype, 0);
            fprintf(CgMessageFile(), " %s", GetAtomString(atable, lSymb->name));
            PrintType(lSymb->type, 0);
            fprintf(CgMessageFile(), "\n");
        }
        lSymb = lSymb->details.fun.overload;
    }
#endif
    return fSymb;
} // lResolveOverloadedFunction

/*
 * NewFunctionCallOperator() - Construct a function call node.  Check types of parameters,
 *         resolve overloaded function, etc.
 *
 */

expr *NewFunctionCallOperator(SourceLoc *loc, expr *funExpr, expr *actuals)
{
    binary *result = NULL;
    Type *funType, *formalType, *actualType;
    TypeList *lFormals;
    expr *lExpr, *lActuals;
    Symbol *lSymb;
    int paramno, inout;
    int lop, lsubop = FUN_CALL_OP;
    int IsMethodCall = 0;

    lSymb = NULL;
    if (funExpr->common.kind == BINARY_N && funExpr->bin.op == MEMBER_SELECTOR_OP &&
        funExpr->bin.right->common.kind == SYMB_N && IsFunction(funExpr->bin.right->sym.symbol))
    {
        // "l.f(x)": the method f with l as its first argument ("this")
        lExpr = ArgumentList(loc, NULL, funExpr->bin.left);
        lExpr->bin.right = actuals;
        actuals = lExpr;
        funExpr = funExpr->bin.right;
        IsMethodCall = 1;
    }
    funType = funExpr->common.type;
    if (IsCategory(funType, TYPE_CATEGORY_FUNCTION)) {
        lop = FUN_CALL_OP;
        lsubop = 0;
        if (funExpr->common.kind == SYMB_N) {
            lSymb = funExpr->sym.symbol;
            if (lSymb->kind == FUNCTION_S) {
                Symbol *lProduct = NULL;

                if (actuals && actuals->bin.right && !actuals->bin.right->bin.right &&
                    !strcmp(GetAtomString(atable, lSymb->name), "mul") &&
                    !LookUpLocalSymbol(GlobalScope, lSymb->name))      // the library's
                    lProduct = lMatrixProductFunction(loc, actuals->bin.left->common.type,
                                                      actuals->bin.right->bin.left->common.type);
                if (lProduct) {
                    lSymb = funExpr->sym.symbol = lProduct;
                    funType = funExpr->common.type = lSymb->type;
                } else if (lSymb->details.fun.overload) {
                    lSymb = lResolveOverloadedFunction(loc, lSymb, actuals);
                    funExpr->sym.symbol = lSymb;
                    funType = funExpr->common.type = lSymb->type;
                }
                if (funType->properties & TYPE_MISC_INTERNAL) {
                    lop = FUN_BUILTIN_OP;
                    lsubop = (lSymb->details.fun.group << 16) | lSymb->details.fun.index;
                } else {
                    actuals = lAddDefaultArguments(loc, lSymb, actuals);
                }
            } else {
                InternalError(loc, ERROR_S_SYMBOL_NOT_FUNCTION, GetAtomString(atable, lSymb->name));
                lSymb = NULL;
            }
        }
        lFormals = funType->fun.paramtypes;
        lActuals = actuals;
        paramno = 0;
        while (lFormals && lActuals) {
            paramno++;
            formalType = lFormals->type;
            actualType = lActuals->common.type;
            inout = 0;
            if (!(formalType->properties & TYPE_QUALIFIER_OUT) && lIsRowOrColumn(formalType, actualType)) {
                lActuals->bin.left = lRowOrColumn(loc, lActuals->bin.left, formalType);
                actualType = lActuals->common.type = lActuals->bin.left->common.type;
            }
            if ((formalType->properties & TYPE_QUALIFIER_IN) ||
                !(formalType->properties & TYPE_QUALIFIER_INOUT))
                inout |= 1;
            if (formalType->properties & TYPE_QUALIFIER_OUT) {
                inout |= 2;
                lExpr = lActuals->bin.left;
                if (lExpr) {
                    if (lExpr->common.IsLValue) {
                        if (!(GetQualifiers(actualType) & TYPE_QUALIFIER_CONST)) {
                            if (IsSameUnqualifiedType(formalType, actualType) &&
                                IsPacked(formalType) == IsPacked(actualType))
                            {
                                SUBOP_SET_MASK(lActuals->bin.subop, inout);
                            } else {
                                SemanticError(loc, ERROR_D_OUT_PARAM_NOT_SAME_TYPE, paramno);
                            }
                        } else {
                            SemanticError(loc, ERROR_D_OUT_PARAM_IS_CONST, paramno);
                        }
                    } else {
                        SemanticError(loc, ERROR_D_OUT_PARAM_NOT_LVALUE, paramno);
                    }
                }
            } else if (ConvertType(lActuals->bin.left, formalType, actualType, &lExpr, 0, 0)) {
                lActuals->bin.left = lExpr;
                SUBOP_SET_MASK(lActuals->bin.subop, inout);
            } else {
                SemanticError(loc, ERROR_D_INCOMPATIBLE_PARAMETER, paramno);
            }
            lFormals = lFormals->next;
            lActuals = lActuals->bin.right;
        }
        if (lFormals) {
            if (!IsVoid(lFormals->type))
                SemanticError(loc, ERROR___TOO_FEW_PARAMS);
        } else if (lActuals) {
            SemanticError(loc, ERROR___TOO_MANY_PARAMS);
        }
        result = NewBinopSubNode(lop, lsubop, funExpr, actuals);
        result->IsLValue = 0;
        result->IsConst = 0;
        result->HasSideEffects |= (lSymb && lSymb->details.fun.HasOutParams) | IsMethodCall;
        result->type = funExpr->common.type->fun.rettype;
    } else {
        SemanticError(loc, ERROR___CALL_OF_NON_FUNCTION);
    }
    if (!result) {
        result = NewBinopNode(FUN_CALL_OP, funExpr, actuals);
        result->type = UndefinedType;
    }
    return (expr *) result;
} // NewFunctionCallOperator

/*
 * NewSimpleAssignment() - Build a new simple assignment expression.
 *
 */

expr *NewSimpleAssignment(SourceLoc *loc, expr *fVar, expr *fExpr, int InInit)
{
    int lop, subop, base, len, vqualifiers, vdomain, edomain;
    Type *vType, *eType;
    expr *lExpr;

    vType = fVar->common.type;
    eType = fExpr->common.type;
    vqualifiers = GetQualifiers(vType);
    vdomain = GetDomain(vType);
    edomain = GetDomain(eType);
    if (!fVar->common.IsLValue)
        SemanticError(loc, ERROR___ASSIGN_TO_NON_LVALUE);
    //if ((vqualifiers & TYPE_QUALIFIER_CONST) && !InInit)
    if (fVar->common.IsConst && !InInit)
        SemanticError(loc, ERROR___ASSIGN_TO_CONST_VALUE);
    if (vdomain == TYPE_DOMAIN_UNIFORM && edomain == TYPE_DOMAIN_VARYING)
        SemanticError(loc, ERROR___ASSIGN_VARYING_TO_UNIFORM);
    fExpr = lRowOrColumn(loc, fExpr, vType);
    eType = fExpr->common.type;
    if (IsScalar(eType) && IsMatrix(vType, &len, &subop)) {
        fExpr = NewCastOperator(loc, fExpr, GetStandardType(GetBase(vType), len, subop));  // "m = 0"
    } else if (ConvertType(fExpr, vType, eType, &lExpr, InInit, 0)) {
        fExpr = lExpr;
    } else {
        if (vType != UndefinedType && eType != UndefinedType)
            SemanticError(loc, ERROR___ASSIGN_INCOMPATIBLE_TYPES);
    }
    base = GetBase(vType);
    if (IsScalar(vType)) {
        lop = ASSIGN_OP;
        subop = SUBOP__(base);
    } else if (IsVector(vType, &len)) {
        lop = ASSIGN_V_OP;
        subop = SUBOP_V(len, base);
    } else {
        lop = ASSIGN_GEN_OP;
        subop = SUBOP__(base);
    }
    lExpr = (expr *) NewBinopSubNode(lop, subop, fVar, fExpr);
    lExpr->common.type = vType;
    return lExpr;
} // NewSimpleAssignment

/*
 * NewSimpleAssignmentStmt() - Build a new simple assignment statement.
 *
 */

stmt *NewSimpleAssignmentStmt(SourceLoc *loc, expr *fVar, expr *fExpr, int InInit)
{
    return (stmt *) NewExprStmt(loc, NewSimpleAssignment(loc, fVar, fExpr, InInit));
} // NewSimpleAssignmentStmt

/*
 * NewCompoundAssignment() - Build a new simple assignment statement.
 *
 */

stmt *NewCompoundAssignmentStmt(SourceLoc *loc, opcode op, expr *fVar, expr *fExpr)
{
    return (stmt *) NewExprStmt(loc, (expr *) NewBinopNode(op, fVar, fExpr));
} // NewCompoundAssignment

/*
 * NewBitAssignmentExpr() - "a &= b", "a |= b", "a ^= b", "a <<= b", "a >>= b".
 */

expr *NewBitAssignmentExpr(SourceLoc *loc, opcode op, int name, expr *fVar, expr *fExpr)
{
    if (fVar->common.HasSideEffects) {
        SemanticError(loc, ERROR_S_INVALID_OPERANDS, GetAtomString(atable, name));      // "a[i++] |= b"
        return fVar;
    }
    return NewAssignmentExpr(loc, ASSIGN_OP, fVar, NewBinaryOperator(loc, op, name, DupExpr(fVar), fExpr, 1));
} // NewBitAssignmentExpr

/*
 * NewAssignmentExpr() - "a = b", "a += b" as an expression, its value a's after it: an operand
 *         ("a = b = c", "(a = b) > c") or, more often, a statement (ExpressionStmt). Counted
 *         until ExpressionStmt finds it to be one: ExpandAssignmentValuesStmt has work if any
 *         is left.
 */

expr *NewAssignmentExpr(SourceLoc *loc, opcode op, expr *fVar, expr *fExpr)
{
    expr *lExpr;
    int len, len2, iop, name;

    if (op == ASSIGN_OP) {
        lExpr = NewSimpleAssignment(loc, fVar, fExpr, 0);
    } else if (IsMatrix(fVar->common.type, &len, &len2) && !fVar->common.HasSideEffects &&
               op != ASSIGNMOD_OP) {
        // "m *= s": row by row (functions are inlined before other compound assignments expand)
        iop = op == ASSIGNPLUS_OP ? ADD_OP : op == ASSIGNMINUS_OP ? SUB_OP : op == ASSIGNSTAR_OP ? MUL_OP : DIV_OP;
        name = op == ASSIGNPLUS_OP ? '+' : op == ASSIGNMINUS_OP ? '-' : op == ASSIGNSTAR_OP ? '*' : '/';
        lExpr = NewSimpleAssignment(loc, fVar, NewBinaryOperator(loc, iop, name, DupExpr(fVar), fExpr, 0), 0);
    } else {
        lExpr = (expr *) NewBinopNode(op, fVar, fExpr);
        lExpr->common.type = fVar->common.type;
    }
    lExpr->common.HasSideEffects = 1;
    Cg->valueAssigns++;
    return lExpr;
} // NewAssignmentExpr

/*
 * NewIncDecOperator() - "a++", "--a": of a's type.
 */

expr *NewIncDecOperator(opcode op, expr *fExpr)
{
    expr *lExpr = (expr *) NewUnopNode(op, fExpr);

    lExpr->common.type = fExpr->common.type;
    lExpr->common.HasSideEffects = 1;
    if (op == PREINC_OP || op == PREDEC_OP)
        Cg->valueAssigns++;     // "a += 1"
    return lExpr;
} // NewIncDecOperator

/*
 * ExpressionStmt() - An expression as a statement: its value is not used.
 */

stmt *ExpressionStmt(SourceLoc *loc, expr *fExpr)
{
    if (fExpr && ((fExpr->common.kind == BINARY_N && lIsAssignment(fExpr)) ||
                  (fExpr->common.kind == UNARY_N &&
                   (fExpr->un.op == PREINC_OP || fExpr->un.op == PREDEC_OP))))
        Cg->valueAssigns--;
    return (stmt *) NewExprStmt(loc, fExpr);
} // ExpressionStmt

static int lIsAssignment(expr *fExpr)
{
    if (fExpr->common.kind != BINARY_N)
        return 0;
    switch (fExpr->bin.op) {
    case ASSIGN_OP: case ASSIGN_V_OP: case ASSIGN_GEN_OP:
    case ASSIGNMINUS_OP: case ASSIGNMOD_OP: case ASSIGNPLUS_OP: case ASSIGNSLASH_OP:
    case ASSIGNSTAR_OP:
        return 1;
    default:
        return 0;
    }
} // lIsAssignment

/*
 * Conditions of loops. A call is inlined before its statement, and an assignment in an
 * expression becomes a statement before it: in a loop's condition both would run once, before
 * the loop. Where a pass may change what the condition gives, the test goes into the body:
 * "while (f(a)) B" is "for (;;) { if (!f(a)) break; B }".
 */

typedef struct LoopCond_Rec {
    int nvars, calls, userCalls, changes;
    Symbol *vars[32];
} LoopCond;

static expr *lFindCall(expr *fExpr, void *arg1, int arg2)
{
    LoopCond *lCond = (LoopCond *) arg1;
    Symbol *lSymb;
    int ii;

    if (fExpr->common.kind == BINARY_N && fExpr->bin.op == FUN_CALL_OP) {
        lCond->calls++;
        lSymb = fExpr->bin.left->common.kind == SYMB_N ? fExpr->bin.left->sym.symbol : NULL;
        if (lSymb && GlobalScope && LookUpLocalSymbol(GlobalScope, lSymb->name))
            lCond->userCalls++;
    } else if (fExpr->common.kind == SYMB_N && fExpr->sym.op == VARIABLE_OP) {
        for (ii = 0; ii < lCond->nvars && lCond->vars[ii] != fExpr->sym.symbol; ii++)
            ;
        if (ii == lCond->nvars) {
            if (lCond->nvars == 32)
                lCond->changes = 1;     // too many to follow
            else
                lCond->vars[lCond->nvars++] = fExpr->sym.symbol;
        }
    }
    return fExpr;
} // lFindCall

static void lNoteWritten(expr *fExpr, LoopCond *lCond)
{
    int ii;

    while (fExpr) {
        if (fExpr->common.kind == SYMB_N)
            break;
        if (fExpr->common.kind == UNARY_N)
            fExpr = fExpr->un.arg;
        else if (fExpr->common.kind == BINARY_N)
            fExpr = fExpr->bin.left;
        else
            return;
    }
    if (!fExpr)
        return;
    for (ii = 0; ii < lCond->nvars; ii++) {
        if (lCond->vars[ii] == fExpr->sym.symbol)
            lCond->changes = 1;
    }
    // a function of the program's may read a global variable
    if (lCond->userCalls && GlobalScope &&
        LookUpLocalSymbol(GlobalScope, fExpr->sym.symbol->name) == fExpr->sym.symbol)
        lCond->changes = 1;
} // lNoteWritten

static expr *lFindWrite(expr *fExpr, void *arg1, int arg2)
{
    LoopCond *lCond = (LoopCond *) arg1;

    if (lIsAssignment(fExpr)) {
        lNoteWritten(fExpr->bin.left, lCond);
    } else if (fExpr->common.kind == UNARY_N &&
               (fExpr->un.op == PREINC_OP || fExpr->un.op == PREDEC_OP ||
                fExpr->un.op == POSTINC_OP || fExpr->un.op == POSTDEC_OP)) {
        lNoteWritten(fExpr->un.arg, lCond);
    } else if (fExpr->common.kind == BINARY_N && fExpr->bin.op == FUN_ARG_OP &&
               (SUBOP_GET_MASK(fExpr->bin.subop) & 2)) {
        lNoteWritten(fExpr->bin.left, lCond);
    } else if (fExpr->common.kind == BINARY_N && fExpr->bin.op == FUN_CALL_OP &&
               fExpr->bin.left->common.kind == SYMB_N && lCond->userCalls) {
        // a function called in the loop may write a global variable the condition's reads, a
        // method its object
        if (fExpr->bin.left->sym.symbol && GlobalScope &&
            (LookUpLocalSymbol(GlobalScope, fExpr->bin.left->sym.symbol->name) ||
             (fExpr->bin.left->sym.symbol->properties & SYMB_IS_METHOD)))
            lCond->changes = 1;
    } else if (fExpr->common.kind == BINARY_N && fExpr->bin.op == FUN_CALL_OP &&
               fExpr->bin.left->common.kind == SYMB_N && fExpr->bin.left->sym.symbol &&
               (fExpr->bin.left->sym.symbol->properties & SYMB_IS_METHOD) && fExpr->bin.right) {
        lNoteWritten(fExpr->bin.right->bin.left, lCond);
    }
    return fExpr;
} // lFindWrite

// A continue of this loop's (not of one in it)?
static int lHasContinue(stmt *fStmt)
{
    for (; fStmt; fStmt = fStmt->commonst.next) {
        switch (fStmt->commonst.kind) {
        case CONTINUE_STMT:
            return 1;
        case IF_STMT:
            if (lHasContinue(fStmt->ifst.thenstmt) || lHasContinue(fStmt->ifst.elsestmt))
                return 1;
            break;
        case BLOCK_STMT:
            if (lHasContinue(fStmt->blockst.body))
                return 1;
            break;
        default:
            break;
        }
    }
    return 0;
} // lHasContinue

stmt *NewLoopStmt(SourceLoc *loc, stmtkind kind, stmt *init, expr *cond, stmt *step, stmt *body)
{
    LoopCond lCond;
    stmt *lTest, *lBody, *lStmt;
    expr *lFirst;

    memset(&lCond, 0, sizeof(lCond));
    if (!cond)
        cond = GenBoolConst(1);         // "for (;;)"
    else {
        PostApplyToNodes(lFindCall, cond, &lCond, 0);
        if (cond->common.HasSideEffects) {
            lCond.changes = 1;
        } else if (lCond.calls) {
            PostApplyToExpressions(lFindWrite, body, &lCond, 0);
            PostApplyToExpressions(lFindWrite, step, &lCond, 0);
        } else {
            lCond.changes = 0;
        }
    }
    if (!lCond.changes) {
        if (kind == FOR_STMT)
            return (stmt *) NewForStmt(loc, init, cond, step, body);
        return (stmt *) NewWhileStmt(loc, kind, cond, body);
    }
    lTest = (stmt *) NewIfStmt(loc, GenBoolNot(cond), NewJumpStmt(loc, BREAK_STMT), NULL);
    lBody = body ? (stmt *) NewBlockStmt(loc, body) : NULL;
    if (kind != DO_STMT) {
        lBody = AddStmt(lTest, lBody);
    } else if (!lHasContinue(body)) {
        lBody = AddStmt(lBody, lTest);
    } else {
        // "do { ... continue; ... } while (c)": the test at the start of every pass but the first
        lFirst = (expr *) NewSymbNode(VARIABLE_OP, UniqueSymbol(CurrentScope, BooleanType, VARIABLE_S));
        init = NewSimpleAssignmentStmt(loc, lFirst, GenBoolConst(1), 1);
        lTest = (stmt *) NewIfStmt(loc, GenBoolNot(DupExpr(lFirst)), lTest, NULL);
        lStmt = NewSimpleAssignmentStmt(loc, DupExpr(lFirst), GenBoolConst(0), 1);
        lBody = AddStmt(AddStmt(lTest, lStmt), lBody);
    }
    return (stmt *) NewForStmt(loc, init, GenBoolConst(1), step, (stmt *) NewBlockStmt(loc, lBody));
} // NewLoopStmt

/*
 * NewCommaOperator() - "(a, b)": b's value; a kept for what it does ("(x = 1, y)").
 */

expr *NewCommaOperator(SourceLoc *loc, expr *lExpr, expr *rExpr)
{
    expr *result;

    if (!lExpr->common.HasSideEffects)
        return rExpr;
    result = (expr *) NewBinopNode(COMMA_OP, lExpr, rExpr);
    result->common.type = rExpr->common.type;
    return result;
} // NewCommaOperator

#if 000
/*
 * NewMaskedAssignment() - Add a new masked assignment to an assignment statement.
 *
 * "fStmt" is an assignment stmt of the form: "exp" or "var = exp" ...
 * Returns a stmt of the form: "var@@mask = exp" or "var@@mask = (var = exp)" ...
 *
 */

stmt *NewMaskedAssignment(SourceLoc *loc, int mask, expr *fExpr, stmt *fStmt)
{
    int lop, subop, base, len;
    expr *lExpr;
    Type *lType;
    char str[5];
    int ii, kk;

    if (!fExpr->common.IsLValue)
        SemanticError(loc, ERROR___ASSIGN_TO_NON_LVALUE);
    if (ConvertType(fStmt->exprst.exp, fExpr->common.type, fStmt->exprst.exp->common.type,
                    &lExpr, 0)) {
        fStmt->exprst.exp = lExpr;
    } else {
        SemanticError(loc, ERROR___ASSIGN_INCOMPATIBLE_TYPES);
    }
    lType = fExpr->common.type;
    base = GetBase(lType);
    if (IsScalar(lType)) {
        SemanticError(loc, ERROR___MASKED_ASSIGN_TO_VAR);
        lop = ASSIGN_OP;
        subop = SUBOP__(base);
    } else if (IsVector(lType, &len)) {
        if (len > 4) {
            SemanticError(loc, ERROR_S_VECTOR_OPERAND_GR_4, "@@");
            len = 4;
        }
        if ((~0 << len) & mask) {
            kk = 0;
            for (ii = len; ii < 4; ii++) {
                if (mask & (1 << ii))
                    str[kk++] = "xyzw"[ii];
            }
            str[kk] = '\0';
            SemanticError(loc, ERROR_S_MASKED_ASSIGN_NON_EXISTENT, str);
            mask &= (1 << len) - 1;
        }
        lop = ASSIGN_MASKED_KV_OP;
        subop = SUBOP_KV(mask, len, base);
    } else {
        SemanticError(loc, ERROR___MASKED_ASSIGN_TO_VAR);
        lop = ASSIGN_GEN_OP;
        subop = SUBOP__(base);
    }
    fStmt->exprst.exp = (expr *) NewBinopSubNode(lop, subop, fExpr, fStmt->exprst.exp);
    fStmt->exprst.exp->common.type = lType;
    return fStmt;
} // NewMaskedAssignment

/*
 * NewConditionalAssignment() - Add a new simple assignment to an assignment statement.
 *
 * "fStmt" is an assignment stmt of the form: "exp" or "var = exp" ...
 * Returns a stmt of the form: "var@@(cond) = exp" or "var@@(cond) = (var = exp)" ...
 *
 */

stmt *NewConditionalAssignment(SourceLoc *loc, expr *fcond, expr *fExpr, stmt *fStmt)
{
    int lop, subop, base, len, clen;
    expr *lExpr;
    Type *lType, *ctype;

    if (!fExpr->common.IsLValue)
        SemanticError(loc, ERROR___ASSIGN_TO_NON_LVALUE);
    if (ConvertType(fStmt->exprst.exp, fExpr->common.type, fStmt->exprst.exp->common.type,
                    &lExpr, 0)) {
        fStmt->exprst.exp = lExpr;
    } else {
        SemanticError(loc, ERROR___ASSIGN_INCOMPATIBLE_TYPES);
    }
    lType = fExpr->common.type;
    base = GetBase(lType);
    ctype = fcond->common.type;
    if (IsScalar(lType)) {
        if (!IsScalar(ctype))
            SemanticError(loc, ERROR___SCALAR_BOOL_EXPR_EXPECTED);
        lop = ASSIGN_COND_OP;
        subop = SUBOP__(base);
    } else if (IsVector(lType, &len)) {
        if (len > 4) {
            SemanticError(loc, ERROR_S_VECTOR_OPERAND_GR_4, "@@()");
            len = 4;
        }
        if (IsScalar(ctype)) {
            lop = ASSIGN_COND_SV_OP;
        } else {
            lop = ASSIGN_COND_V_OP;
            if (IsVector(ctype, &clen)) {
                if (clen != len)
                    SemanticError(loc, ERROR_S_VECTOR_OPERANDS_DIFF_LEN, "@@()");
            } else {
                SemanticError(loc, ERROR_S_INVALID_CONDITION_OPERAND);
            }
        }
        subop = SUBOP_V(len, base);
    } else {
        lop = ASSIGN_COND_GEN_OP;
        subop = SUBOP__(base);
    }
    fStmt->exprst.exp = (expr *) NewTriopSubNode(lop, subop, fExpr, fcond, fStmt->exprst.exp);
    fStmt->exprst.exp->common.type = lType;
    return fStmt;
} // NewConditionalAssignment
#endif

/*************************************** misc: ******************************************/

/* 
 * InitTempptr() -- initialize the tempptr fields of an expr node -- designed
 *   be passed as an argument to ApplyToXXXX.  Sets tempptr[0] to its arg1
 *   argument and clears the rest of tempptr to NULL
 */

void InitTempptr(expr *fExpr, void *arg1, int arg2)
{
    fExpr->common.tempptr[0] = arg1;
    memset(&fExpr->common.tempptr[1], 0,
           sizeof(fExpr->common.tempptr) - sizeof(fExpr->common.tempptr[0]));
} // InitTempptr

/********************************** Error checking: ******************************************/

ErrorLoc *ErrorLocsFirst = NULL;
ErrorLoc *ErrorLocsLast = NULL;
int ErrorPending = 0;

/*
 * RecordErrorPos() - Record the fact that an error token was seen at source location LOC.
 *
 * Error tokens should be encountered in source line order, so we just add them to the end of
 * the list of error locations.
 */

void RecordErrorPos(SourceLoc *loc)
{
    ErrorLoc *eloc = (ErrorLoc *) malloc(sizeof(ErrorLoc));

    eloc->loc = *loc;
    eloc->hit = 0;
    eloc->next = NULL;
    if (ErrorLocsFirst == NULL) {
        ErrorLocsFirst = eloc;
    } else {
        ErrorLocsLast->next = eloc;
    }
    ErrorLocsLast = eloc;

    // If an error has been generated during parsing before the error
    // token was seen, then we mark this error token as being hit and
    // clear the error pending flag.

    if (ErrorPending) {
        eloc->hit = 1;
        ErrorPending = 0;
    }
} // RecordErrorPos

/*
 * MarkErrorPosHit() - Upon seeing an error at LOC, mark the
 * corresponding error location as hit.
 */

void MarkErrorPosHit(SourceLoc *loc)
{
    ErrorLoc *eloc;
    ErrorLoc *match = NULL;

    for (eloc = ErrorLocsFirst; eloc != NULL; eloc = eloc->next) {
        if (loc->line <= eloc->loc.line) {
            match = eloc;
        } else {
            break;
        }
    }
    
    // If we found an error token location that comes after LOC, then
    // mark it as hit, otherwise, we haven't seen the error token yet,
    // so make a note that there's an error pending.

    if (match != NULL) {
        match->hit = 1;
    } else {
        ErrorPending = 1;
    }
} // MakeErrorPosHit

/*
 * CheckAllErrorsGenerated() - Verify that at least one error was
 * generated in the appropriate location for each error token that
 * appeared in the program.
 */

void CheckAllErrorsGenerated(void)
{
    ErrorLoc *eloc;

    // Turn off ErrorMode so we can generate real errors for the
    // absence of errors.
    Cg->options.ErrorMode = 0;

    for (eloc = ErrorLocsFirst; eloc != NULL; eloc = eloc->next) {
        if (eloc->hit == 0) {
            SemanticError (&(eloc->loc), ERROR___NO_ERROR);
        }
    }
} // CheckAllErrorsGenerated

///////////////////////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////// End of support.c //////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

