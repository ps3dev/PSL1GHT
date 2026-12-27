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
// check.c
//

#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "slglobals.h"
static int CheckFunctionDefinition(Scope *fScope, Symbol *funSymb, int IsProgram);

#define NOT_CHECKED     0
#define BEING_CHECKED   1
#define ALREADY_CHECKED 2

/*
 * CheckSymbolTree()
 *
 */

static int CheckSymbolTree(Scope *fScope, Symbol *fSymb, int IsProgram)
{
    int count = 0;

    if (fSymb) {
        Cg->theHAL->CheckDefinition(&fSymb->loc, fSymb->name, fSymb->type);
        count += CheckSymbolTree(fScope, fSymb->left, IsProgram);
        count += CheckSymbolTree(fScope, fSymb->right, IsProgram);
    }
    return count;
} // CheckSymbolTree

/*
 * CheckParamsAndLocals() - Check this functions format parameters and local variables
 *         for unallowed things.
 */

static int CheckParamsAndLocals(Symbol *funSymb, int IsProgram)
{
    Scope *lScope;
    int count = 0;

    lScope = funSymb->details.fun.locals;
    count += CheckSymbolTree(lScope, lScope->symbols, IsProgram);
    return count;
} // CheckParamsAndLocals

/*
 * BuildProgramReturnAssignments() - Insert a series of assignment statements before each return
 *         statement to set the values of the program's result for these memeners.  (Should only
 *         be applied to the main program.)  Deletes the return statement.
 */

struct BuildReturnAssignments {
    Scope *globalScope;
    Symbol *program;
};

static stmt *BuildProgramReturnAssignments(stmt *fStmt, void *arg1, int arg2)
{
    struct BuildReturnAssignments *lstr;
    Symbol *program, *lSymb, *voutVar, *outSymb, *retSymb;
    Type *lType, *rettype;
    expr *lExpr, *rexpr, *returnVar, *outputVar;
    Scope *lScope, *gScope, *voutScope;
    stmt *lStmt, *stmtlist;
    int category, len, lname;

    if (fStmt->commonst.kind == RETURN_STMT) {
        lstr = (struct BuildReturnAssignments *) arg1;
        gScope = lstr->globalScope;
        program = lstr->program;
        lType = program->type;
        rettype = lType->fun.rettype;
        category = GetCategory(rettype);
        if (IsVoid(rettype)) {
            fStmt = NULL;
        } else {
            if (category == TYPE_CATEGORY_STRUCT) {
                stmtlist = NULL;
                voutVar = Cg->theHAL->varyingOut;
                voutScope = voutVar->type->str.members;
                lScope = rettype->str.members;
                lSymb = lScope->symbols;
                while (lSymb) {
                    // Create an assignment statement of the bound variable to the $vout member:
                    lname = lSymb->details.var.semantics ? lSymb->details.var.semantics : lSymb->name;
                    outSymb = LookUpLocalSymbol(voutScope, lname);
                    retSymb = LookUpLocalSymbol(lScope, lSymb->name);
                    if (outSymb && retSymb) {
                        // outSymb may not be in the symbol table if it's a "hidden" register.
                        returnVar = DupExpr(fStmt->returnst.exp);
                        outputVar = (expr *) NewSymbNode(VARIABLE_OP, voutVar);
                        lExpr = GenMemberReference(outputVar, outSymb);
                        rexpr = GenMemberReference(returnVar, retSymb);
                        if (IsScalar(lSymb->type) || IsVector(lSymb->type, &len)) {
                            rexpr = DepthValue(&program->loc, rexpr, outSymb->type);
                            if (!rexpr) {
                                lSymb = lSymb->next;
                                continue;
                            }
                            lStmt = NewSimpleAssignmentStmt(&program->loc, lExpr, rexpr, 0);
                            stmtlist = ConcatStmts(stmtlist, lStmt);
                        } else if (IsVaryingRows(lSymb->type) && lSymb->details.var.semantics) {
                            // One $vout member per element (see BuildSemanticStructs):
                            int k;

                            for (k = 0; k < lSymb->type->arr.numels; k++) {
                                outSymb = LookUpLocalSymbol(voutScope,
                                              ArrayElementSemantic(lSymb->details.var.semantics, k));
                                if (!outSymb)
                                    continue;
                                lExpr = GenMemberReference((expr *) NewSymbNode(VARIABLE_OP, voutVar), outSymb);
                                rexpr = NewIndexOperator(&program->loc,
                                            GenMemberReference(DupExpr(fStmt->returnst.exp), retSymb),
                                            (expr *) NewIConstNode(ICONST_OP, k, TYPE_BASE_INT));
                                lStmt = NewSimpleAssignmentStmt(&program->loc, lExpr, rexpr, 0);
                                stmtlist = ConcatStmts(stmtlist, lStmt);
                            }
                        } else {
                            FatalError("Return of unsupported type");
                            // xxx
                        }
                    }
                    lSymb = lSymb->next;
                }
                fStmt = stmtlist;
            } else if (program->details.fun.retVar) {
                // Return value bound by function semantics (see BuildSemanticStructs):
                voutVar = Cg->theHAL->varyingOut;
                voutScope = voutVar->type->str.members;
                outSymb = LookUpLocalSymbol(voutScope, program->details.fun.semantics);
                if (outSymb && IsVaryingRows(rettype)) {
                    // a matrix: one $vout member per row
                    int k;

                    stmtlist = NULL;
                    for (k = 0; k < rettype->arr.numels; k++) {
                        outSymb = LookUpLocalSymbol(voutScope, ArrayElementSemantic(program->details.fun.semantics, k));
                        if (!outSymb)
                            continue;
                        lExpr = GenMemberReference((expr *) NewSymbNode(VARIABLE_OP, voutVar), outSymb);
                        rexpr = NewIndexOperator(&program->loc, DupExpr(fStmt->returnst.exp),
                                                 (expr *) NewIConstNode(ICONST_OP, k, TYPE_BASE_INT));
                        lStmt = NewSimpleAssignmentStmt(&program->loc, lExpr, rexpr, 0);
                        stmtlist = ConcatStmts(stmtlist, lStmt);
                    }
                    fStmt = stmtlist;
                } else if (outSymb && !(rexpr = DepthValue(&program->loc, DupExpr(fStmt->returnst.exp), outSymb->type))) {
                    fStmt = NULL;
                } else if (outSymb) {
                    lExpr = GenMemberReference((expr *) NewSymbNode(VARIABLE_OP, voutVar), outSymb);
                    if (IsVector(outSymb->type, &len) && IsVector(rettype, &lname) && len != lname)
                        rexpr = GenConvertVectorLength(rexpr, GetBase(rettype), lname, len);
                    fStmt = NewSimpleAssignmentStmt(&program->loc, lExpr, rexpr, 0);
                } else {
                    fStmt = NULL;	// hidden register
                }
            } else {
                // Already reported:
                // SemanticError(&program->loc, ERROR_S_PROGRAM_MUST_RETURN_STRUCT,
                //               GetAtomString(atable, program->name));
            }
        }
    }
    return fStmt;
} // BuildProgramReturnAssignments

/*
 * ReportFunctionErrors() - Print the messages kept of the functions the program calls
 *         (scanner.c), directly or through others.
 */

#define CALL_REPORTED 0x7a11

static void lReportCalls(stmt *fStmt);

static expr *lReportCall(expr *fExpr, void *arg1, int arg2)
{
    Symbol *fun;

    if (fExpr->common.kind != BINARY_N || fExpr->bin.op != FUN_CALL_OP || !fExpr->bin.left ||
        fExpr->bin.left->common.kind != SYMB_N)
        return fExpr;
    fun = fExpr->bin.left->sym.symbol;
    if (!fun || !IsFunction(fun) || (fun->properties & SYMB_IS_BUILTIN) || fun->flags == CALL_REPORTED)
        return fExpr;
    fun->flags = CALL_REPORTED;
    ReportFunctionMessages(fun);
    lReportCalls(fun->details.fun.statements);
    return fExpr;
} // lReportCall

static void lReportCalls(stmt *fStmt)
{
    PostApplyToExpressions(lReportCall, fStmt, NULL, 0);
} // lReportCalls

void ReportFunctionErrors(Scope *fScope)
{
    if (Cg->funErrorList) {
        if (fScope->programs) {
            SetSymbolFlagsList(fScope, 0);
            lReportCalls(fScope->initStmts);
            lReportCalls(fScope->programs->symb->details.fun.statements);
        }
        ResetFunctionMessages();
    }
} // ReportFunctionErrors

/*
 * CheckNodeForUndefinedFunctions() - Check an expression nodefor calls to undefined functions.
 *
 */

static expr *CheckNodeForUndefinedFunctions(expr *fExpr, void *arg1, int arg2)
{
    Symbol *lSymb;
    expr *lExpr;
    int *count = (int *) arg1;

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
                if (IsFunction(lSymb) && (lSymb->properties & SYMB_IS_METHOD) &&
                    lSymb->type->fun.paramtypes->type->str.unqualifiedtype->str.IsInterface)
                {
                    // a method of an interface: one of a struct's (ResolveInterfaceCalls)
                } else if (IsFunction(lSymb)) {
                    if (!(lSymb->properties & SYMB_IS_DEFINED)) {
                        SemanticError(Cg->pLastSourceLoc, ERROR_S_CALL_UNDEF_FUN,
                                      GetAtomString(atable, lSymb->name));
                        count++;
                    } else {
                        if (lSymb->flags == BEING_CHECKED) {
                            SemanticError(Cg->pLastSourceLoc, ERROR_S_RECURSION,
                                          GetAtomString(atable, lSymb->name));
                            count++;
                        } else {
                            CheckFunctionDefinition(NULL, lSymb, 0);
                        }
                    }
                }
            }
        }
        break;
    case TRINARY_N:
        break;
    default:
        assert(!"bad kind to CheckNodeForUndefinedFunctions()");
        break;
    }
    return fExpr;
} // CheckNodeForUndefinedFunctions

/*
 * CheckExpressionForUndefinedFunctions() - Check an expression for calls to undefined functions.
 *
 */

static expr *CheckExpressionForUndefinedFunctions(expr *fExpr, void *arg1, int arg2)
{
    PostApplyToNodes(CheckNodeForUndefinedFunctions, fExpr, arg1, arg2);
    return fExpr;
} // CheckExpressionForUndefinedFunctions

/*
 * CheckNodeForUnsupportedOperators() - Check a node for operators not supported
 *         in the target profile.
 */

static expr *CheckNodeForUnsupportedOperators(expr *fExpr, void *arg1, int arg2)
{
    int *count = (int *) arg1;

    switch (fExpr->common.kind) {
    case DECL_N:
    case SYMB_N:
    case CONST_N:
        break;
    case UNARY_N:
        if (!Cg->theHAL->IsValidOperator(Cg->pLastSourceLoc, opcode_atom[fExpr->un.op], fExpr->un.op,
                                         fExpr->un.subop))
        {
            *count++;
        }
        break;
    case BINARY_N:
        if (!Cg->theHAL->IsValidOperator(Cg->pLastSourceLoc, opcode_atom[fExpr->bin.op], fExpr->bin.op,
                                         fExpr->bin.subop))
        {
            *count++;
        }
        break;
    case TRINARY_N:
        if (!Cg->theHAL->IsValidOperator(Cg->pLastSourceLoc, opcode_atom[fExpr->tri.op], fExpr->tri.op,
                                         fExpr->tri.subop))
        {
            *count++;
        }
        break;
    default:
        assert(!"bad kind to CheckNodeForUnsupportedOperators()");
        break;
    }
    return fExpr;
} // CheckNodeForUnsupportedOperators

/*
 * CheckForUnsupportedVariables() - Check for references to object that are not supported
 *         by the target profile.
 */

static expr *CheckForUnsupportedVariables(expr *fExpr, void *arg1, int arg2)
{
    int *count = (int *) arg1;

    switch (fExpr->common.kind) {
    case SYMB_N:
        if (fExpr->sym.op == VARIABLE_OP) {
            ///lSymb = fExpr->sym.symbol;
        }
        break;
    case DECL_N:
    case CONST_N:
    case UNARY_N:
    case BINARY_N:
    case TRINARY_N:
        break;
    default:
        assert(!"bad kind to CheckForUnsupportedVariables()");
        break;
    }
    return fExpr;
} // CheckForUnsupportedVariables

/*
 * FindGlobalCopies() - "I in_global; ... main(uniform I IN) { in_global = IN; ... }": a global
 *         struct or sampler the program assigns before anything reads it is a variable of its
 *         own, no parameter.
 */

static expr *lFindReader(expr *fExpr, void *arg1, int arg2)
{
    Symbol *lSymb;

    if (fExpr->common.kind == SYMB_N && fExpr->sym.op == VARIABLE_OP) {
        lSymb = fExpr->sym.symbol;
        if (lSymb == ((Symbol **) arg1)[0] ||
            (lSymb && IsFunction(lSymb) && !(lSymb->properties & SYMB_IS_BUILTIN)))
            ((Symbol **) arg1)[1] = lSymb;
    }
    return fExpr;
} // lFindReader

void FindGlobalCopies(Scope *fScope, Symbol *program)
{
    stmt *lStmt, *lBefore;
    expr *lExpr;
    Symbol *lSymb, *lFound[2];

    for (lStmt = program->details.fun.statements; lStmt; lStmt = lStmt->commonst.next) {
        lExpr = lStmt->commonst.kind == EXPR_STMT ? lStmt->exprst.exp : NULL;
        if (!lExpr || lExpr->common.kind != BINARY_N ||
            (lExpr->bin.op != ASSIGN_OP && lExpr->bin.op != ASSIGN_GEN_OP) ||
            lExpr->bin.left->common.kind != SYMB_N || lExpr->bin.left->sym.op != VARIABLE_OP)
            continue;
        lSymb = lExpr->bin.left->sym.symbol;
        if (!(lSymb->properties & SYMB_NEEDS_BINDING) ||
            !(IsStruct(lSymb->type) ||
              (IsScalar(lSymb->type) && Cg->theHAL->IsTexobjBase(GetBase(lSymb->type)))))
            continue;
        lFound[0] = lSymb;
        lFound[1] = NULL;
        PostApplyToNodes(lFindReader, lExpr->bin.right, lFound, 0);
        PostApplyToExpressions(lFindReader, fScope->initStmts, lFound, 0);
        for (lBefore = program->details.fun.statements; lBefore != lStmt && !lFound[1];
             lBefore = lBefore->commonst.next) {
            stmt *lNext = lBefore->commonst.next;

            lBefore->commonst.next = NULL;      // this one alone
            PostApplyToExpressions(lFindReader, lBefore, lFound, 0);
            lBefore->commonst.next = lNext;
        }
        if (!lFound[1])
            lSymb->properties &= ~SYMB_NEEDS_BINDING;
    }
} // FindGlobalCopies

/*
 * CheckForGlobalUniformReferences() - Check for references to previously unreferenced non-static
 *         uniform global variables.  These must have explicit or implied semantics.  Add them to
 *         to the $uniform connector and insert an initialization statement at the start of main.
 */

static expr *CheckForGlobalUniformReferences(expr *fExpr, void *arg1, int arg2)
{
    int category, domain, qualifiers;
    Symbol *lSymb;
    Type *lType;
    int gname;

    switch (fExpr->common.kind) {
    case SYMB_N:
        if (fExpr->sym.op == VARIABLE_OP) {
            lSymb = fExpr->sym.symbol;
            lType = fExpr->sym.type;
            category = GetCategory(lType);
            domain = GetDomain(lSymb->type);
            qualifiers = GetQualifiers(lSymb->type);
            if (lSymb->properties & SYMB_NEEDS_BINDING) {
                // This is a non-static global and has not yet been bound
                gname = 0;
                BindDefaultSemantic(lSymb, category, gname);
            }
        }
        break;
        default:
        break;
    }
    return fExpr;
} // CheckForGlobalUniformReferences

/*
 * Early returns. A return before the end of a function skips what follows it, which nothing
 * after the parser knows: program returns become output assignments (BuildProgramReturnAssignments)
 * and an inlined function's returns assignments to its result, each path's code running on. So a
 * statement list is cut after its return, and what follows an if, block or nested list holding a
 * return goes into it (into both branches of an if, the copy behind a return dropped there): each
 * path then ends at its one return. A return in a loop body leaves the loop first
 * (LowerLoopReturns). (A program is lowered
 * before BuildSemanticStructs appends its output copies, which then follow every path.)
 *
 * Where both branches of such an if have a path running past their end ("if (a) { if (b)
 * return; x; }" with no else), the copies would both stay, each computed under its own
 * condition once the ifs are flattened: there a flag set at the end of each branch says the
 * function goes on, and what follows runs once, under "if (flag)".
 */
static int ContainsReturn(stmt *fStmt)
{
    for (; fStmt; fStmt = fStmt->commonst.next) {
        switch (fStmt->commonst.kind) {
        case RETURN_STMT:
            return 1;
        case IF_STMT:
            if (ContainsReturn(fStmt->ifst.thenstmt) || ContainsReturn(fStmt->ifst.elsestmt))
                return 1;
            break;
        case WHILE_STMT:
        case DO_STMT:
            if (ContainsReturn(fStmt->whilest.body))
                return 1;
            break;
        case FOR_STMT:
            if (ContainsReturn(fStmt->forst.body))
                return 1;
            break;
        case BLOCK_STMT:
            if (ContainsReturn(fStmt->blockst.body))
                return 1;
            break;
        default:
            break;
        }
    }
    return 0;
} // ContainsReturn

/*
 * FallsThrough() - Some path through fStmt reaches its end (none if a return ends every one).
 */
static int FallsThrough(stmt *fStmt)
{
    for (; fStmt; fStmt = fStmt->commonst.next) {
        switch (fStmt->commonst.kind) {
        case RETURN_STMT:
            return 0;
        case IF_STMT:
            if (!FallsThrough(fStmt->ifst.thenstmt) && !FallsThrough(fStmt->ifst.elsestmt))
                return 0;
            break;
        case BLOCK_STMT:
            if (!FallsThrough(fStmt->blockst.body))
                return 0;
            break;
        default:
            break;
        }
    }
    return 1;
} // FallsThrough

static stmt *SetFlagStmt(SourceLoc *loc, Symbol *flag, int value)
{
    return NewSimpleAssignmentStmt(loc, (expr *) NewSymbNode(VARIABLE_OP, flag),
                                   (expr *) NewBConstNode(BCONST_OP, value, TYPE_BASE_BOOLEAN), 0);
} // SetFlagStmt

/*
 * LowerLoopReturns() - The returns inside loops: "return e;" keeps its value, sets a flag and
 *         breaks out ("r = e; done = true; break;"), a loop around that one breaks too where the
 *         flag is set, and behind the outermost loop the function returns ("if (done) return r;"),
 *         which LowerEarlyReturns then takes as any other. Each outermost loop has a flag and a
 *         value of its own. fType: the function's result; done, result: of the loop fList is in.
 */
static stmt *LowerLoopReturns(stmt *fList, Scope *fScope, Type *fType, Symbol *done, Symbol *result)
{
    stmt *lStmt, *rest, *prev = NULL, *first, **body;
    Symbol *lDone, *lResult;
    SourceLoc *loc;

    for (lStmt = fList; lStmt; prev = lStmt, lStmt = rest) {
        rest = lStmt->commonst.next;
        loc = &lStmt->commonst.loc;
        switch (lStmt->commonst.kind) {
        case RETURN_STMT:
            if (!done)
                break;
            first = SetFlagStmt(loc, done, 1);
            first->commonst.next = NewJumpStmt(loc, BREAK_STMT);        // (what follows never runs)
            if (result && lStmt->returnst.exp) {
                lStmt = NewSimpleAssignmentStmt(loc, (expr *) NewSymbNode(VARIABLE_OP, result),
                                                lStmt->returnst.exp, 1);
                lStmt->commonst.next = first;
                first = lStmt;
            }
            if (prev)
                prev->commonst.next = first;
            else
                fList = first;
            return fList;
        case IF_STMT:
            lStmt->ifst.thenstmt = LowerLoopReturns(lStmt->ifst.thenstmt, fScope, fType, done, result);
            lStmt->ifst.elsestmt = LowerLoopReturns(lStmt->ifst.elsestmt, fScope, fType, done, result);
            break;
        case BLOCK_STMT:
            lStmt->blockst.body = LowerLoopReturns(lStmt->blockst.body, fScope, fType, done, result);
            break;
        case WHILE_STMT:
        case DO_STMT:
        case FOR_STMT:
            body = lStmt->commonst.kind == FOR_STMT ? &lStmt->forst.body : &lStmt->whilest.body;
            if (!ContainsReturn(*body))
                break;
            lDone = done;
            lResult = result;
            if (!done) {
                lDone = UniqueSymbol(fScope, BooleanType, VARIABLE_S);
                if (!IsVoid(fType))
                    lResult = UniqueSymbol(fScope, fType, VARIABLE_S);
                first = SetFlagStmt(loc, lDone, 0);
                first->commonst.next = lStmt;
                if (prev)
                    prev->commonst.next = first;
                else
                    fList = first;
            }
            *body = LowerLoopReturns(*body, fScope, fType, lDone, lResult);
            if (done)
                first = NewJumpStmt(loc, BREAK_STMT);
            else
                first = (stmt *) NewReturnStmt(loc, NULL, lResult ? (expr *) NewSymbNode(VARIABLE_OP, lResult) : NULL);
            first = (stmt *) NewIfStmt(loc, (expr *) NewSymbNode(VARIABLE_OP, lDone), first, NULL);
            first->commonst.next = rest;
            lStmt->commonst.next = first;
            lStmt = first;
            break;
        default:
            break;
        }
    }
    return fList;
} // LowerLoopReturns

static stmt *LowerReturns(stmt *fList, Scope *fScope)
{
    stmt *lStmt, *rest, *prev = NULL, *guard;
    Symbol *flag;

    for (lStmt = fList; lStmt; prev = lStmt, lStmt = lStmt->commonst.next) {
        switch (lStmt->commonst.kind) {
        case RETURN_STMT:
            lStmt->commonst.next = NULL;        // never runs
            if (!lStmt->returnst.exp) {         // nothing left to do: gone (a void function)
                if (prev)
                    prev->commonst.next = NULL;
                else
                    fList = NULL;
            }
            return fList;
        case BLOCK_STMT:
            if (ContainsReturn(lStmt->blockst.body)) {
                lStmt->blockst.body = LowerReturns(ConcatStmts(lStmt->blockst.body, lStmt->commonst.next), fScope);
                lStmt->commonst.next = NULL;
                return fList;
            }
            break;
        case IF_STMT:
            if (ContainsReturn(lStmt->ifst.thenstmt) || ContainsReturn(lStmt->ifst.elsestmt)) {
                rest = lStmt->commonst.next;
                lStmt->commonst.next = NULL;
                if (rest && fScope && FallsThrough(lStmt->ifst.thenstmt) && FallsThrough(lStmt->ifst.elsestmt)) {
                    flag = UniqueSymbol(fScope, BooleanType, VARIABLE_S);
                    lStmt->ifst.thenstmt = ConcatStmts(lStmt->ifst.thenstmt, SetFlagStmt(&lStmt->commonst.loc, flag, 1));
                    lStmt->ifst.elsestmt = ConcatStmts(lStmt->ifst.elsestmt, SetFlagStmt(&lStmt->commonst.loc, flag, 1));
                    lStmt->ifst.thenstmt = LowerReturns(lStmt->ifst.thenstmt, fScope);
                    lStmt->ifst.elsestmt = LowerReturns(lStmt->ifst.elsestmt, fScope);
                    guard = (stmt *) NewIfStmt(&lStmt->commonst.loc, (expr *) NewSymbNode(VARIABLE_OP, flag),
                                               LowerReturns(rest, fScope), NULL);
                    lStmt->commonst.next = guard;
                    rest = SetFlagStmt(&lStmt->commonst.loc, flag, 0);
                    rest->commonst.next = lStmt;
                    if (prev)
                        prev->commonst.next = rest;
                    else
                        fList = rest;
                    return fList;
                }
                if (rest) {
                    lStmt->ifst.thenstmt = ConcatStmts(lStmt->ifst.thenstmt, DuplicateStatementTree(rest));
                    lStmt->ifst.elsestmt = ConcatStmts(lStmt->ifst.elsestmt, rest);
                }
                lStmt->ifst.thenstmt = LowerReturns(lStmt->ifst.thenstmt, fScope);
                lStmt->ifst.elsestmt = LowerReturns(lStmt->ifst.elsestmt, fScope);
                return fList;
            }
            break;
        default:
            break;
        }
    }
    return fList;
} // LowerReturns

/*
 * LowerEarlyReturns() - Give the function's statements their returns at the ends of paths only.
 */

void LowerEarlyReturns(Symbol *funSymb)
{
    Scope *lScope = funSymb->details.fun.locals;
    Type *lType = funSymb->type->fun.rettype;

    if (!IsVoid(lType) && GetQualifiers(lType)) {
        lType = DupType(lType);
        ClearTypeMisc(lType, TYPE_QUALIFIER_MASK);
    }
    funSymb->details.fun.statements = LowerReturns(LowerLoopReturns(funSymb->details.fun.statements, lScope, lType,
                                                                    NULL, NULL), lScope);
} // LowerEarlyReturns

/*
 * CheckForReturnStmts() - Issue an error if a return statement is encountered.
 *
 */

static stmt *CheckForReturnStmts(stmt *fStmt, void *arg1, int arg2)
{
    if (fStmt->commonst.kind == RETURN_STMT)
        SemanticError(&fStmt->commonst.loc, ERROR___RETURN_NOT_LAST);
    return fStmt;
} // CheckForReturnStmts

/*
 * CheckForUnsupportedStatements() - Issue an error if an unsupported statement is encountered.
 *
 */

static stmt *CheckForUnsupportedStatements(stmt *fStmt, void *arg1, int arg2)
{
	int *count = (int *) arg1;
    if (fStmt) {
        if (!Cg->theHAL->CheckStatement(&fStmt->commonst.loc, fStmt))
            *count++;
    }
    return fStmt;
} // CheckForUnsupportedStatements

/*
 * BindUnboundUniformMembers() - Bind any members that are currently unbound.  Must be a
 *         uniform pseudo-connector.
 */

static void BindUnboundUniformMembers(SymbolList *fList)
{
    Symbol *lSymb;
    Binding *lBind;

    while (fList != NULL) {
        lSymb = fList->symb;
        if (lSymb) {
            lBind = lSymb->details.var.bind;
            if (lBind && !(lBind->none.properties & BIND_IS_BOUND)) {
                if (!Cg->theHAL->BindUniformUnbound(&lSymb->loc, lSymb, lBind)) {
                    SemanticWarning(&lSymb->loc, WARNING_S_CANT_BIND_UNIFORM_VAR,
                                    GetAtomString(atable, lSymb->name));
                }
            }
        }
        fList = fList->next;
    }
} // BindUnboundUniformMembers

/*
 * CheckFunctionDefinition()
 *
 */

static int CheckFunctionDefinition(Scope *fScope, Symbol *funSymb, int IsProgram)
{
    int count = 0;
    stmt *lStmt;

    if (funSymb->flags == NOT_CHECKED) {
        funSymb->flags = BEING_CHECKED;
        if (!IsProgram)     // (a program's are lowered before its output copies: BuildSemanticStructs)
            LowerEarlyReturns(funSymb);
        lStmt = funSymb->details.fun.statements;
        CheckParamsAndLocals(funSymb, IsProgram);
        if (IsProgram) {
            struct BuildReturnAssignments lstr;

            lstr.globalScope = fScope;
            lstr.program = funSymb;
            lStmt = PreApplyToStatements(BuildProgramReturnAssignments, lStmt, &lstr, 0);
            funSymb->details.fun.statements = lStmt;	// the first statement may have been replaced
        }
        ApplyToTopExpressions(CheckExpressionForUndefinedFunctions, lStmt, &count, 0);
        PostApplyToExpressions(CheckNodeForUnsupportedOperators, lStmt, &count, 0);
        PostApplyToExpressions(CheckForUnsupportedVariables, lStmt, &count, 0);
        PostApplyToExpressions(CheckForGlobalUniformReferences, lStmt, 0, 0);
        PreApplyToStatements(CheckForUnsupportedStatements, lStmt, &count, 0);
        if (Cg->theHAL->GetCapsBit(CAPS_RESTRICT_RETURNS)) {
            while (lStmt) {
                if (lStmt->commonst.next)
                    CheckForReturnStmts(lStmt, NULL, 0);
                PostApplyToChildStatements(CheckForReturnStmts, lStmt, NULL, 0);
                lStmt = lStmt->commonst.next;
            }
        }
        funSymb->flags = ALREADY_CHECKED;
    }
    return count;
} // CheckFunctionDefinition

/*
 * CheckFunctionDefinitions() - Walk a function and check for errors:
 *     1. see if any functions it calls aren't defined,
 *     2. detect recursion,
 *     3. detect early return statements,
 *     4. check for unsupported operators in the target profile.
 *     5. Build uniform and varying pseudo structs: $vin. $vout. $main, $global
 */

int CheckFunctionDefinitions(SourceLoc *loc, Scope *fScope, Symbol *program)
{
    int count;

    SetSymbolFlagsList(fScope, NOT_CHECKED);
    count = CheckFunctionDefinition(fScope, program, 1);
    // what the values of static globals name and call: "static float3 t = float3(k, f(k), 1);"
    ApplyToTopExpressions(CheckExpressionForUndefinedFunctions, fScope->initStmts, &count, 0);
    PostApplyToExpressions(CheckNodeForUnsupportedOperators, fScope->initStmts, &count, 0);
    PostApplyToExpressions(CheckForUnsupportedVariables, fScope->initStmts, &count, 0);
    PostApplyToExpressions(CheckForGlobalUniformReferences, fScope->initStmts, 0, 0);
    SetStructMemberOffsets(Cg->theHAL->varyingIn->type);
    SetStructMemberOffsets(Cg->theHAL->varyingOut->type);
    BindUnboundUniformMembers(Cg->theHAL->uniformParam);
    BindUnboundUniformMembers(Cg->theHAL->uniformGlobal);
    return count;
} // CheckFunctionDefinitions

///////////////////////////////////////////////////////////////////////////////////////////////
//////////////////////////////////// Check Connector Usage ////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * CheckConnectorUsage() - Check connector usage for illegal references.
 *
 */

static expr *CheckConnectorUsage(expr *fExpr, void *arg1, int arg2)
{
    int WeAreWriting = arg2;
    Symbol *lSymb;
    expr *lExpr;
    Binding *lBind;

    lExpr = fExpr;
    if (fExpr) {
        switch (fExpr->common.kind) {
        case SYMB_N:
            lSymb = lExpr->sym.symbol;
            if (lSymb->properties & SYMB_IS_CONNECTOR_REGISTER) {
                if (!(lSymb->properties & (SYMB_CONNECTOR_CAN_WRITE | SYMB_CONNECTOR_CAN_READ))) {
                    SemanticError(Cg->pLastSourceLoc, ERROR_S_CMEMBER_NOT_VISIBLE,
                                  GetAtomString(atable, lSymb->name));
                } else {
                    if (WeAreWriting) {
                        if (!(lSymb->properties & SYMB_CONNECTOR_CAN_WRITE)) {
                            SemanticError(Cg->pLastSourceLoc, ERROR_S_CMEMBER_NOT_WRITABLE,
                                          GetAtomString(atable, lSymb->name));
                        }
                    } else {
                        if (!(lSymb->properties & SYMB_CONNECTOR_CAN_READ)) {
                            SemanticError(Cg->pLastSourceLoc, ERROR_S_CMEMBER_NOT_READABLE,
                                          GetAtomString(atable, lSymb->name));
                        }
                    }
                }
            }
            break;
        case CONST_N:
            break;
        case UNARY_N:
            fExpr->un.arg = CheckConnectorUsage(fExpr->un.arg, arg1, arg2);
            break;
        case BINARY_N:
            switch (fExpr->bin.op) {
            case MEMBER_SELECTOR_OP:
                lExpr = fExpr->bin.right;
                if (lExpr && lExpr->common.kind == SYMB_N && WeAreWriting) {
                    // Mark connector registers that are written.
                    lSymb = lExpr->sym.symbol;
                    lBind = lSymb->details.var.bind;
                    if (lBind)
                        lBind->none.properties |= BIND_WAS_WRITTEN;
                }
                fExpr->bin.left = CheckConnectorUsage(fExpr->bin.left, arg1, arg2);
                fExpr->bin.right = CheckConnectorUsage(fExpr->bin.right, arg1, arg2);
                lExpr = fExpr;
                break;
            case ASSIGN_OP:
            case ASSIGN_V_OP:
            case ASSIGN_GEN_OP:
            case ASSIGN_MASKED_KV_OP:
                fExpr->bin.left = CheckConnectorUsage(fExpr->bin.left, arg1, 1);
                fExpr->bin.right = CheckConnectorUsage(fExpr->bin.right, arg1, 0);
                break;
            case FUN_ARG_OP:
                arg2 = SUBOP_GET_MASK(fExpr->bin.subop) & 2 ? 1 : 0;
                fExpr->bin.left = CheckConnectorUsage(fExpr->bin.left, arg1, arg2);
                fExpr->bin.right = CheckConnectorUsage(fExpr->bin.right, arg1, 0);
                break;
            default:
                fExpr->bin.left = CheckConnectorUsage(fExpr->bin.left, arg1, arg2);
                fExpr->bin.right = CheckConnectorUsage(fExpr->bin.right, arg1, arg2);
                break;
            }
            break;
        case TRINARY_N:
            switch (fExpr->bin.op) {
            case ASSIGN_COND_OP:
            case ASSIGN_COND_V_OP:
            case ASSIGN_COND_SV_OP:
            case ASSIGN_COND_GEN_OP:
                fExpr->tri.arg1 = CheckConnectorUsage(fExpr->tri.arg1, arg1, 1);
                fExpr->tri.arg2 = CheckConnectorUsage(fExpr->tri.arg2, arg1, 0);
                fExpr->tri.arg3 = CheckConnectorUsage(fExpr->tri.arg3, arg1, 0);
                break;
            default:
                fExpr->tri.arg1 = CheckConnectorUsage(fExpr->tri.arg1, arg1, arg2);
                fExpr->tri.arg2 = CheckConnectorUsage(fExpr->tri.arg2, arg1, arg2);
                fExpr->tri.arg3 = CheckConnectorUsage(fExpr->tri.arg3, arg1, arg2);
                break;
            }
            break;
        default:
            FatalError("bad kind to CheckConnectorUsage()");
            break;
        }
    } else {
        lExpr = NULL;
    }
    return lExpr;
} // CheckConnectorUsage

/*
 * CheckConnectorUsageMain() - Check connector usage for illegal references.
 *
 */

void CheckConnectorUsageMain(Symbol *program, stmt *fStmt)
{
    Symbol *outConn, *lSymb;
    Type *cType;
    int len, cid;
    Binding *lBind;

    outConn = Cg->theHAL->varyingOut;
    if (!outConn || !outConn->type)
        return;
    cType = outConn->type;
    cid = cType->str.variety;
    len = Cg->theHAL->GetConnectorRegister(cid, 1, -1, NULL);
    ApplyToTopExpressions(CheckConnectorUsage, fStmt, NULL, 0);
    lSymb = Cg->theHAL->varyingOut->type->str.members->symbols;
    // This doesn't work!  The output value is always written by the return statement!  RSG
    while (lSymb) {
        lBind = lSymb->details.var.bind;
        if (lBind) {
            if ((lBind->none.properties & BIND_WRITE_REQUIRED) &&
                !(lBind->none.properties & BIND_WAS_WRITTEN))
            {
                SemanticWarning(&program->loc, WARNING_S_CMEMBER_NOT_WRITTEN,
                    GetAtomString(atable, lBind->conn.rname));
            }
        }
        lSymb = lSymb->next;
    }
} // CheckConnectorUsageMain

///////////////////////////////////////////////////////////////////////////////////////////////

/*
 * CheckForHiddenVaryingReferences() - Check for references to varying l-values with the
 *         "hidden" semantic bit set.  These shouldn't be referenced in this profile.
 */

expr *CheckForHiddenVaryingReferences(expr *fExpr, void *arg1, int arg2)
{
    Binding *lBind;
    Symbol *lSymb;
    Type *lType;

    switch (fExpr->common.kind) {
    case SYMB_N:
        if (fExpr->sym.op == VARIABLE_OP || fExpr->sym.op == MEMBER_OP) {
            lSymb = fExpr->sym.symbol;
            if (lSymb->kind == VARIABLE_S) {
                lType = fExpr->sym.type;
                lBind = lSymb->details.var.bind;
                if (lBind && lBind->none.properties & BIND_HIDDEN) {
                    SemanticError(Cg->pLastSourceLoc, ERROR_SS_VAR_SEMANTIC_NOT_VISIBLE,
                        GetAtomString(atable, lSymb->name),
                        GetAtomString(atable, lBind->conn.rname));
                }
            }
        }
        break;
        default:
        break;
    }
    return fExpr;
} // CheckForHiddenVaryingReferences

///////////////////////////////////////////////////////////////////////////////////////////////
//////////////////////////////////////// End of check.c ///////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////
