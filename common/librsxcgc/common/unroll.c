/*
 * unroll.c
 *
 * Unrolls for loops whose trip count is known at compile time, so that code generators for
 * straight-line code can compile them:
 *
 *     for (i = A; i REL B; i = i + C) body      (also i = i - C, i = C + i, and i++/i-- forms)
 *
 * where A, B and C are constants or variables that the whole program assigns exactly once, from
 * a constant ("static const int N = 3;" reaches the code generator as the global initialisation
 * "N = 3;"). The body must not assign the counter. The loop becomes its init statements, one copy
 * of the body per iteration with the counter replaced by its value, and a final assignment of the
 * counter's exit value. Other loops are left alone. A loop with
 * break is unrolled only on request (CAPS_UNROLL_BREAK_LOOPS) or where its counter picks a vector's
 * component (IndexesComponent): each copy first sets the counter, so
 * that it holds the value of the iteration that broke out, and a break becomes an if around what
 * follows it, as a continue does (below; WithoutBreak), or where that would copy much, the copies
 * go into "do { ... } while (false)", which the break leaves.
 *
 * A while or do loop is unrolled the same way where its condition is "i REL B", a constant set i
 * just ahead of it, and its body steps i once, in a statement of its own that no break or
 * continue comes before (UnrollWhile).
 *
 * It runs before if statements are flattened (CAPS_UNROLL_LOOPS), so a loop inside an if that is
 * unrolled no longer keeps the if from becoming conditional assignments.
 *
 * A loop unrolled loses its continue statements first (RemoveContinue), and so does every loop
 * where a profile has no continue (CAPS_NO_CONTINUE): what follows one runs only on the paths that
 * do not take it, "if (c) continue; s;" becoming "if (c) { } else { s; }", as the reference
 * compiler has them (a for loop's step runs after the body all the same).
 *
 * RemoveDeadBranches, after the loops, resolves conditions known at compile time.
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "slglobals.h"
#include "unroll.h"

/* memory.h maps these to the current scope's pool; the symbol table here is released at the end. */
#undef realloc
#undef free
#define realloc(p, n)	mem_Check(realloc(p, n))

/* A variable and what the program assigns to it. */
typedef struct UnrollSym {
	Symbol *sym;
	int defs;				/* number of assignments */
	int isConst;			/* its one assignment stores a constant */
	double value;
} UnrollSym;

static struct {
	UnrollSym *syms;
	int nsyms, maxsyms;
	int maxIterations;
	int allowBreak;			/* unroll loops with break too */
	int removeContinue;		/* from every loop, not only from those unrolled */
	int *hash, hashSize;	/* number + 1 of a symbol in syms, 0 for none (FindSym) */
	int tooLong;			/* a countable loop exceeded maxIterations */
	SourceLoc tooLongLoc;
} U;

static int SymHash(Symbol *s)
{
	return (int) (((size_t) s >> 4 ^ (size_t) s >> 13) & (U.hashSize - 1));
}

static UnrollSym *FindSym(Symbol *s, int add)
{
	int i, k;

	if(add && U.nsyms == U.maxsyms) {
		U.maxsyms = U.maxsyms ? U.maxsyms * 2 : 64;
		U.syms = (UnrollSym *) realloc(U.syms, U.maxsyms * sizeof(UnrollSym));
		U.hashSize = U.maxsyms * 2;
		U.hash = (int *) realloc(U.hash, U.hashSize * sizeof(int));
		memset(U.hash, 0, U.hashSize * sizeof(int));
		for(i = 0; i < U.nsyms; i++) {
			for(k = SymHash(U.syms[i].sym); U.hash[k]; k = (k + 1) & (U.hashSize - 1))
				;
			U.hash[k] = i + 1;
		}
	}
	if(!U.nsyms && !add)
		return NULL;
	for(k = SymHash(s); U.hash[k]; k = (k + 1) & (U.hashSize - 1)) {
		if(U.syms[U.hash[k] - 1].sym == s)
			return &U.syms[U.hash[k] - 1];
	}
	if(!add)
		return NULL;
	U.hash[k] = U.nsyms + 1;
	memset(&U.syms[U.nsyms], 0, sizeof(UnrollSym));
	U.syms[U.nsyms].sym = s;
	return &U.syms[U.nsyms++];
}

static int IsAssign(expr *e)
{
	if(e->common.kind == BINARY_N) {
		switch(e->bin.op) {
		case ASSIGN_OP: case ASSIGN_V_OP: case ASSIGN_GEN_OP: case ASSIGN_MASKED_KV_OP:
		case ASSIGNMINUS_OP: case ASSIGNMOD_OP: case ASSIGNPLUS_OP: case ASSIGNSLASH_OP:
		case ASSIGNSTAR_OP:
			return 1;
		}
	} else if(e->common.kind == TRINARY_N) {
		switch(e->tri.op) {
		case ASSIGN_COND_OP: case ASSIGN_COND_V_OP: case ASSIGN_COND_SV_OP: case ASSIGN_COND_GEN_OP:
			return 1;
		}
	}
	return 0;
}

static expr *AssignTarget(expr *e)
{
	return e->common.kind == BINARY_N ? e->bin.left : e->tri.arg1;
}

/* The variable an lvalue writes: strips swizzles, write masks, indexing and member selection. */
static Symbol *TargetSymbol(expr *e)
{
	while(e) {
		if(e->common.kind == SYMB_N)
			return e->sym.op == VARIABLE_OP ? e->sym.symbol : NULL;
		if(e->common.kind == UNARY_N)
			e = e->un.arg;
		else if(e->common.kind == BINARY_N)
			e = e->bin.left;
		else
			return NULL;
	}
	return NULL;
}

static int IsVar(expr *e, Symbol *s)
{
	return e && e->common.kind == SYMB_N && e->sym.op == VARIABLE_OP && e->sym.symbol == s;
}

static int IsFloatBase(int base)
{
	return base == TYPE_BASE_FLOAT || base == TYPE_BASE_CFLOAT;
}

/* Does st hold a statement of kind (BREAK_STMT, CONTINUE_STMT) of this loop, not of an inner one? */
static int HasJump(stmt *st, int kind)
{
	for(; st; st = st->commonst.next) {
		switch(st->commonst.kind) {
		case BREAK_STMT:
		case CONTINUE_STMT:
			if(st->commonst.kind == kind)
				return 1;
			break;
		case IF_STMT:
			if(HasJump(st->ifst.thenstmt, kind) || HasJump(st->ifst.elsestmt, kind))
				return 1;
			break;
		case BLOCK_STMT:
			if(HasJump(st->blockst.body, kind))
				return 1;
			break;
		default:
			break;
		}
	}
	return 0;
}

/* The value of a scalar constant expression: a literal, a variable assigned once from a constant,
   and casts and negation of those. */
static int ConstValue(expr *e, double *val)
{
	UnrollSym *u;
	int base;

	if(!e)
		return 0;
	switch(e->common.kind) {
	case CONST_N:
		if(!IsScalar(e->common.type))
			return 0;
		base = GetBase(e->common.type);
		*val = IsFloatBase(base) ? e->co.val[0].f : e->co.val[0].i;
		return 1;
	case SYMB_N:
		if(e->sym.op != VARIABLE_OP)
			return 0;
		if(e->sym.symbol && e->sym.symbol->kind == VARIABLE_S && e->sym.symbol->details.var.constinit)
			return ConstValue(e->sym.symbol->details.var.constinit, val);	/* "const int N = 4;" */
		if((u = FindSym(e->sym.symbol, 0)) == NULL || !u->isConst)
			return 0;
		*val = u->value;
		return 1;
	case UNARY_N:
		if(!ConstValue(e->un.arg, val))
			return 0;
		if(e->un.op == NEG_OP) {
			*val = -*val;
			return 1;
		}
		if(e->un.op == CAST_CS_OP) {
			base = GetBase(e->common.type);
			if(!IsFloatBase(base))
				*val = (double) (int) *val;
			return 1;
		}
		return 0;
	default:
		return 0;
	}
}

/********************************* Which variables are constant *********************************/

/* A literal, through casts and negation ("int n = 4;" assigns (int) 4): a value that does not
   depend on when the assignment runs, unlike one read from another variable. */
static int IsLiteral(expr *e)
{
	while(e && e->common.kind == UNARY_N && (e->un.op == NEG_OP || e->un.op == CAST_CS_OP))
		e = e->un.arg;
	return e && e->common.kind == CONST_N;
}

static expr *NoteAssignment(expr *e, void *arg1, int arg2)
{
	UnrollSym *u;
	Symbol *s;
	double v;

	if(IsAssign(e) && (s = TargetSymbol(AssignTarget(e))) != NULL) {
		u = FindSym(s, 1);
		u->defs++;
		u->isConst = 0;
		if(u->defs == 1 && e->common.kind == BINARY_N && e->bin.op == ASSIGN_OP &&
		   IsVar(e->bin.left, s) && IsLiteral(e->bin.right) &&
		   ConstValue(e->bin.right, &v))
		{
			u->isConst = 1;
			u->value = v;
		}
	}
	return e;
}

static void ScanStatements(stmt *st)
{
	for(; st; st = st->commonst.next) {
		switch(st->commonst.kind) {
		case EXPR_STMT:
			PostApplyToNodes(NoteAssignment, st->exprst.exp, NULL, 0);
			break;
		case IF_STMT:
			PostApplyToNodes(NoteAssignment, st->ifst.cond, NULL, 0);
			ScanStatements(st->ifst.thenstmt);
			ScanStatements(st->ifst.elsestmt);
			break;
		case WHILE_STMT:
		case DO_STMT:
			PostApplyToNodes(NoteAssignment, st->whilest.cond, NULL, 0);
			ScanStatements(st->whilest.body);
			break;
		case FOR_STMT:
			ScanStatements(st->forst.init);
			PostApplyToNodes(NoteAssignment, st->forst.cond, NULL, 0);
			ScanStatements(st->forst.step);
			ScanStatements(st->forst.body);
			break;
		case BLOCK_STMT:
			ScanStatements(st->blockst.body);
			break;
		case RETURN_STMT:
			PostApplyToNodes(NoteAssignment, st->exprst.exp, NULL, 0);
			break;
		default:
			break;
		}
	}
}

/****************************************** Copying ******************************************/

static stmt *CopyStatements(stmt *st)
{
	stmt *head = NULL, *last = NULL, *n;

	for(; st; st = st->commonst.next) {
		switch(st->commonst.kind) {
		case EXPR_STMT:
			n = (stmt *) NewExprStmt(&st->commonst.loc, DupExpr(st->exprst.exp));
			break;
		case IF_STMT:
			n = (stmt *) NewIfStmt(&st->commonst.loc, DupExpr(st->ifst.cond),
								   CopyStatements(st->ifst.thenstmt), CopyStatements(st->ifst.elsestmt));
			break;
		case WHILE_STMT:
		case DO_STMT:
			n = (stmt *) NewWhileStmt(&st->commonst.loc, st->whilest.kind, DupExpr(st->whilest.cond),
									  CopyStatements(st->whilest.body));
			break;
		case FOR_STMT:
			n = (stmt *) NewForStmt(&st->commonst.loc, CopyStatements(st->forst.init),
									DupExpr(st->forst.cond), CopyStatements(st->forst.step),
									CopyStatements(st->forst.body));
			break;
		case BLOCK_STMT:
			n = (stmt *) NewBlockStmt(&st->commonst.loc, CopyStatements(st->blockst.body));
			break;
		case RETURN_STMT:
			n = (stmt *) NewReturnStmt(&st->commonst.loc, NULL, DupExpr(st->exprst.exp));
			break;
		case DISCARD_STMT:
			n = (stmt *) NewDiscardStmt(&st->commonst.loc, DupExpr(st->discardst.cond));
			break;
		case COMMENT_STMT:
			n = (stmt *) NewCommentStmt(&st->commonst.loc, GetAtomString(atable, st->commentst.str));
			break;
		case BREAK_STMT:
		case CONTINUE_STMT:
			n = NewJumpStmt(&st->commonst.loc, st->commonst.kind);
			break;
		default:
			assert(!"CopyStatements: unknown statement");
			n = st;
			break;
		}
		if(head)
			last->commonst.next = n;
		else
			head = n;
		last = n;
	}
	return head;
}

/* The statements of a and then those of b. */
static stmt *Append(stmt *a, stmt *b)
{
	stmt *t;

	if(!a)
		return b;
	for(t = a; t->commonst.next; t = t->commonst.next)
		;
	t->commonst.next = b;
	return a;
}

/*
 * The statements st without their jumps of kind (CONTINUE_STMT, BREAK_STMT) to the end of the
 * list: the statements after an if holding one go into both its branches (a copy into the
 * second), where they stop at the jump; a block's statements are run as the list's.
 */
static stmt *RemoveJump(stmt *st, int kind)
{
	stmt *rest;

	if(!st)
		return NULL;
	rest = st->commonst.next;
	switch(st->commonst.kind) {
	case BREAK_STMT:
	case CONTINUE_STMT:
		if(st->commonst.kind == kind)
			return NULL;		/* the rest is never reached */
		break;
	case BLOCK_STMT:
		if(HasJump(st->blockst.body, kind))
			return RemoveJump(Append(st->blockst.body, rest), kind);
		break;
	case IF_STMT:
		if(HasJump(st->ifst.thenstmt, kind) || HasJump(st->ifst.elsestmt, kind)) {
			st->commonst.next = NULL;
			st->ifst.elsestmt = RemoveJump(Append(st->ifst.elsestmt, CopyStatements(rest)), kind);
			st->ifst.thenstmt = RemoveJump(Append(st->ifst.thenstmt, rest), kind);
			return st;
		}
		break;
	default:
		break;
	}
	st->commonst.next = RemoveJump(rest, kind);
	return st;
}

/* The statements of a loop body without the loop's continue statements. */
static stmt *RemoveContinue(stmt *st)
{
	return RemoveJump(st, CONTINUE_STMT);
}

/* The statements in st, those inside others counted too. */
static int CountStatements(stmt *st)
{
	int n = 0;

	for(; st; st = st->commonst.next) {
		n++;
		switch(st->commonst.kind) {
		case IF_STMT:
			n += CountStatements(st->ifst.thenstmt) + CountStatements(st->ifst.elsestmt);
			break;
		case WHILE_STMT:
		case DO_STMT:
			n += CountStatements(st->whilest.body);
			break;
		case FOR_STMT:
			n += CountStatements(st->forst.init) + CountStatements(st->forst.step) + CountStatements(st->forst.body);
			break;
		case BLOCK_STMT:
			n += CountStatements(st->blockst.body);
			break;
		default:
			break;
		}
	}
	return n;
}

/*
 * The n copies of a loop with break: their statements with the break statements gone, what
 * follows one going into an else (as RemoveContinue has it), for a short loop (as the reference
 * compiler has it: what the hardware skips leaving a long one early it runs all of), where that
 * does not make many more statements (each break in an if whose other branch goes on copies what
 * follows); otherwise "do { copies } while (false)", which the break leaves.
 */
#define MAX_BREAK_COPIES 8

static stmt *WithoutBreak(SourceLoc *loc, stmt *copies, int n)
{
	stmt *flat;

	if(n <= MAX_BREAK_COPIES) {
		flat = RemoveJump(CopyStatements(copies), BREAK_STMT);
		if(CountStatements(flat) <= 2 * CountStatements(copies) + 8)
			return flat;
	}
	return (stmt *) NewWhileStmt(loc, DO_STMT, GenBoolConst(0), copies);
}

/* Replaces reads of the counter (arg1) with its value (the constant node arg2 points to). */
static Symbol *replSym;
static expr *replValue;

static expr *ReplaceCounter(expr *e, void *arg1, int arg2)
{
	return IsVar(e, replSym) ? DupExpr(replValue) : e;
}

static void ReplaceInStatements(stmt *st)
{
	for(; st; st = st->commonst.next) {
		switch(st->commonst.kind) {
		case EXPR_STMT:
		case RETURN_STMT:
			st->exprst.exp = PostApplyToNodes(ReplaceCounter, st->exprst.exp, NULL, 0);
			break;
		case IF_STMT:
			st->ifst.cond = PostApplyToNodes(ReplaceCounter, st->ifst.cond, NULL, 0);
			ReplaceInStatements(st->ifst.thenstmt);
			ReplaceInStatements(st->ifst.elsestmt);
			break;
		case WHILE_STMT:
		case DO_STMT:
			st->whilest.cond = PostApplyToNodes(ReplaceCounter, st->whilest.cond, NULL, 0);
			ReplaceInStatements(st->whilest.body);
			break;
		case FOR_STMT:
			ReplaceInStatements(st->forst.init);
			st->forst.cond = PostApplyToNodes(ReplaceCounter, st->forst.cond, NULL, 0);
			ReplaceInStatements(st->forst.step);
			ReplaceInStatements(st->forst.body);
			break;
		case BLOCK_STMT:
			ReplaceInStatements(st->blockst.body);
			break;
		case DISCARD_STMT:
			st->discardst.cond = PostApplyToNodes(ReplaceCounter, st->discardst.cond, NULL, 0);
			break;
		default:
			break;
		}
	}
}

/***************************************** Unrolling *****************************************/

/* Does any statement in st assign the variable s? */
static Symbol *assignSym;
static int assignFound;

static expr *FindAssignment(expr *e, void *arg1, int arg2)
{
	if(IsAssign(e) && TargetSymbol(AssignTarget(e)) == assignSym)
		assignFound = 1;
	return e;
}

static int AssignsIn(stmt *st, Symbol *s)
{
	Symbol *saved = assignSym;
	int found;

	assignSym = s;
	assignFound = 0;
	for(; st && !assignFound; st = st->commonst.next) {
		switch(st->commonst.kind) {
		case EXPR_STMT:
		case RETURN_STMT:
			PostApplyToNodes(FindAssignment, st->exprst.exp, NULL, 0);
			break;
		case IF_STMT:
			PostApplyToNodes(FindAssignment, st->ifst.cond, NULL, 0);
			if(AssignsIn(st->ifst.thenstmt, s) || AssignsIn(st->ifst.elsestmt, s))
				assignFound = 1;
			assignSym = s;
			break;
		case WHILE_STMT:
		case DO_STMT:
			PostApplyToNodes(FindAssignment, st->whilest.cond, NULL, 0);
			if(AssignsIn(st->whilest.body, s))
				assignFound = 1;
			assignSym = s;
			break;
		case FOR_STMT:
			PostApplyToNodes(FindAssignment, st->forst.cond, NULL, 0);
			if(AssignsIn(st->forst.init, s) || AssignsIn(st->forst.step, s) ||
			   AssignsIn(st->forst.body, s))
				assignFound = 1;
			assignSym = s;
			break;
		case BLOCK_STMT:
			if(AssignsIn(st->blockst.body, s))
				assignFound = 1;
			assignSym = s;
			break;
		default:
			break;
		}
	}
	found = assignFound;
	assignSym = saved;
	return found;
}

/* Does the statement st itself (not those after it) assign s? */
static int AssignsInOne(stmt *st, Symbol *s)
{
	stmt *next = st->commonst.next;
	int found;

	st->commonst.next = NULL;
	found = AssignsIn(st, s);
	st->commonst.next = next;
	return found;
}

/* The step "s = s + c", "s = c + s" or "s = s - c" somewhere in e's comma list: c, or 0 if none. */
static int FindStep(expr *e, Symbol *s, double *step, int *nsteps)
{
	expr *r;
	double c;

	if(!e)
		return 1;
	if(e->common.kind == BINARY_N && e->bin.op == COMMA_OP)
		return FindStep(e->bin.left, s, step, nsteps) && FindStep(e->bin.right, s, step, nsteps);
	if(!IsAssign(e) || TargetSymbol(AssignTarget(e)) != s)
		return 1;
	if(e->common.kind != BINARY_N || e->bin.op != ASSIGN_OP || !IsVar(e->bin.left, s))
		return 0;
	r = e->bin.right;
	if(r->common.kind != BINARY_N)
		return 0;
	if(r->bin.op == ADD_OP && IsVar(r->bin.left, s) && ConstValue(r->bin.right, &c)) {
		*step = c;
	} else if(r->bin.op == ADD_OP && IsVar(r->bin.right, s) && ConstValue(r->bin.left, &c)) {
		*step = c;
	} else if(r->bin.op == SUB_OP && IsVar(r->bin.left, s) && ConstValue(r->bin.right, &c)) {
		*step = -c;
	} else {
		return 0;
	}
	(*nsteps)++;
	return 1;
}

static int Compare(int op, double a, double b, int *ok)
{
	*ok = 1;
	switch(op) {
	case LT_OP: return a < b;
	case GT_OP: return a > b;
	case LE_OP: return a <= b;
	case GE_OP: return a >= b;
	case EQ_OP: return a == b;
	case NE_OP: return a != b;
	}
	*ok = 0;
	return 0;
}

/* The comparison with the operands swapped: "B < i" is "i > B". */
static int Mirror(int op)
{
	switch(op) {
	case LT_OP: return GT_OP;
	case GT_OP: return LT_OP;
	case LE_OP: return GE_OP;
	case GE_OP: return LE_OP;
	}
	return op;
}

static expr *ValueNode(Type *t, double v)
{
	if(IsFloatBase(GetBase(t)))
		return (expr *) NewFConstNode(FCONST_OP, (float) v, TYPE_BASE_FLOAT);
	return (expr *) NewIConstNode(ICONST_OP, (int) v, TYPE_BASE_INT);
}

/* The loop condition "i REL B" or "B REL i", B constant: the counter i (NULL if cond is not one). */
static expr *CounterCondition(expr *cond, int *op, double *bound)
{
	expr *ctr = NULL;
	int ok;

	if(!cond || cond->common.kind != BINARY_N)
		return NULL;
	*op = cond->bin.op;
	if(cond->bin.left->common.kind == SYMB_N && ConstValue(cond->bin.right, bound)) {
		ctr = cond->bin.left;
	} else if(cond->bin.right->common.kind == SYMB_N && ConstValue(cond->bin.left, bound)) {
		ctr = cond->bin.right;
		*op = Mirror(*op);
	}
	if(!ctr || ctr->sym.op != VARIABLE_OP || !IsScalar(ctr->common.type))
		return NULL;
	Compare(*op, 0, 0, &ok);
	return ok ? ctr : NULL;
}

/* Copies of st with the counter s read as v. */
static stmt *CopyWithCounter(stmt *st, Symbol *s, Type *t, double v)
{
	stmt *c = CopyStatements(st);

	replSym = s;
	replValue = ValueNode(t, v);
	ReplaceInStatements(c);
	return c;
}

/* Does a statement of st pick a vector's component by s? No hardware does: the loop that counts s
   must be unrolled, with break too. */
static int useFound;

static expr *FindUse(expr *e, void *arg1, int arg2)
{
	if(IsVar(e, (Symbol *) arg1))
		useFound = 1;
	return e;
}

static expr *FindComponentIndex(expr *e, void *arg1, int arg2)
{
	if(e->common.kind == BINARY_N && e->bin.op == ARRAY_INDEX_OP && IsVector(e->bin.left->common.type, NULL))
		PostApplyToNodes(FindUse, e->bin.right, arg1, 0);
	return e;
}

static int IndexesComponent(stmt *st, Symbol *s)
{
	useFound = 0;
	PostApplyToExpressions(FindComponentIndex, st, s, 0);
	return useFound;
}

/*
 * The rest of a step such as "i++, j--, x += i", next to the one of s: the parts before it, which
 * read the counter's old value, and those after it.
 */
static void SplitStep(SourceLoc *loc, expr *e, Symbol *s, stmt **pre, stmt **post, int *past)
{
	stmt **list;

	if(e->common.kind == BINARY_N && e->bin.op == COMMA_OP) {
		SplitStep(loc, e->bin.left, s, pre, post, past);
		SplitStep(loc, e->bin.right, s, pre, post, past);
	} else if(IsAssign(e) && TargetSymbol(AssignTarget(e)) == s) {
		*past = 1;
	} else {
		list = *past ? post : pre;
		*list = Append(*list, (stmt *) NewExprStmt(loc, DupExpr(e)));
	}
}

/* Unrolls one for statement; returns the statements replacing it, or NULL to keep it. */
static stmt *UnrollFor(stmt *st)
{
	expr *ctr, *lhs;
	stmt *init, *head = NULL, *last = NULL, *body, *s2;
	Symbol *s;
	double start = 0, bound, step = 0, v, next;
	stmt *copies = NULL, *lastCopy = NULL;
	stmt *stepPre = NULL, *stepPost = NULL;
	int op, ok, n, nsteps = 0, found = 0, isFloat, hasBreak, past = 0;

	hasBreak = HasJump(st->forst.body, BREAK_STMT);
	if(!(ctr = CounterCondition(st->forst.cond, &op, &bound)))
		return NULL;
	s = ctr->sym.symbol;
	if(hasBreak && !U.allowBreak && !IndexesComponent(st->forst.body, s))
		return NULL;

	/* The init part must give it a constant start value. */
	for(init = st->forst.init; init; init = init->commonst.next) {
		if(init->commonst.kind != EXPR_STMT)
			return NULL;
		lhs = init->exprst.exp;
		if(IsAssign(lhs) && TargetSymbol(AssignTarget(lhs)) == s) {
			if(lhs->common.kind != BINARY_N || lhs->bin.op != ASSIGN_OP ||
			   !IsVar(lhs->bin.left, s) || !ConstValue(lhs->bin.right, &start))
				return NULL;
			found = 1;
		}
	}
	if(!found)
		return NULL;

	/* One step that adds a constant; the body leaves the counter alone. */
	for(s2 = st->forst.step; s2; s2 = s2->commonst.next) {
		if(s2->commonst.kind != EXPR_STMT || !FindStep(s2->exprst.exp, s, &step, &nsteps))
			return NULL;
	}
	if(nsteps != 1 || step == 0 || AssignsIn(st->forst.body, s))
		return NULL;
	for(s2 = st->forst.step; s2; s2 = s2->commonst.next)
		SplitStep(&st->commonst.loc, s2->exprst.exp, s, &stepPre, &stepPost, &past);

	st->forst.body = RemoveContinue(st->forst.body);	/* the copies run one after the other */
	head = CopyStatements(st->forst.init);
	for(last = head; last && last->commonst.next; last = last->commonst.next)
		;
	isFloat = IsFloatBase(GetBase(ctr->common.type));
	for(v = start, n = 0; Compare(op, v, bound, &ok); n++) {
		if(n == U.maxIterations) {
			if(!U.tooLong) {
				U.tooLong = 1;
				U.tooLongLoc = st->commonst.loc;
			}
			return NULL;
		}
		body = CopyWithCounter(st->forst.body, s, ctr->common.type, v);
		if(hasBreak) {
			s2 = NewSimpleAssignmentStmt(&st->commonst.loc, DupExpr(ctr), ValueNode(ctr->common.type, v), 0);
			s2->commonst.next = body;
			body = s2;
		}
		next = isFloat ? (double) (float) (v + step) : v + step;	/* as the program would count */
		body = Append(body, CopyWithCounter(stepPre, s, ctr->common.type, v));
		body = Append(body, CopyWithCounter(stepPost, s, ctr->common.type, next));
		if(body) {
			if(copies)
				lastCopy->commonst.next = body;
			else
				copies = body;
			for(lastCopy = body; lastCopy->commonst.next; lastCopy = lastCopy->commonst.next)
				;
		}
		v = next;
	}
	/* The counter's value after the loop. */
	s2 = NewSimpleAssignmentStmt(&st->commonst.loc, DupExpr(ctr), ValueNode(ctr->common.type, v), 0);
	if(copies)
		lastCopy->commonst.next = s2;
	else
		copies = s2;
	if(hasBreak)
		copies = WithoutBreak(&st->commonst.loc, copies, n);
	if(head)
		last->commonst.next = copies;
	else
		head = copies;
	return head;
}

/*
 * Unrolls one while or do statement whose condition is "i REL B" (see CounterCondition), where
 * before (the statements ahead of it in its list) ends with i set to a constant start value, and
 * whose body steps i once, by a statement of its own (see FindStep) that no break or continue
 * comes before. Each copy reads i as its value before the step up to the step, and as the stepped
 * value after it. Returns the statements replacing it, or NULL to keep it.
 */
static stmt *UnrollWhile(stmt *st, stmt *before)
{
	expr *ctr, *e;
	stmt *body = st->whilest.body, *pre, *prev = NULL, *inc = NULL, *post, *t, *copies = NULL;
	Symbol *s;
	Type *type;
	double start = 0, bound, step = 0, v;
	int op, ok, n, nsteps = 0, found = 0, isFloat, hasBreak;

	if(!(ctr = CounterCondition(st->whilest.cond, &op, &bound)))
		return NULL;
	s = ctr->sym.symbol;
	type = ctr->common.type;

	/* The start value: the last assignment of i ahead of the loop stores a constant. */
	for(t = before; t; t = t->commonst.next) {
		if(!AssignsInOne(t, s))
			continue;
		e = t->commonst.kind == EXPR_STMT ? t->exprst.exp : NULL;
		found = e && e->common.kind == BINARY_N && e->bin.op == ASSIGN_OP && IsVar(e->bin.left, s) &&
				ConstValue(e->bin.right, &start);
	}
	if(!found)
		return NULL;

	/* The body: statements pre, the step inc, statements post. */
	while(body && body->commonst.kind == BLOCK_STMT && !body->commonst.next)
		body = body->blockst.body;
	for(t = body; t; t = t->commonst.next) {
		if(!AssignsInOne(t, s)) {
			if(!inc)
				prev = t;
			continue;
		}
		e = t->commonst.kind == EXPR_STMT ? t->exprst.exp : NULL;
		if(inc || !e || e->common.kind != BINARY_N || e->bin.op != ASSIGN_OP ||	/* the step alone: */
		   !FindStep(e, s, &step, &nsteps) || nsteps != 1)							/* the copies drop it */
			return NULL;
		inc = t;
	}
	if(!inc || step == 0)
		return NULL;
	post = inc->commonst.next;
	hasBreak = HasJump(post, BREAK_STMT);
	if(hasBreak && !U.allowBreak && !IndexesComponent(body, s))
		return NULL;
	if(prev)
		prev->commonst.next = NULL;		/* (for a moment: body is then just the statements before inc) */
	ok = !prev || !(HasJump(body, BREAK_STMT) || HasJump(body, CONTINUE_STMT));
	pre = ok && prev ? CopyStatements(body) : NULL;
	if(prev)
		prev->commonst.next = inc;
	if(!ok)
		return NULL;
	post = RemoveContinue(CopyStatements(post));

	isFloat = IsFloatBase(GetBase(type));
	for(v = start, n = 0; st->commonst.kind == DO_STMT ? (n == 0 || Compare(op, v, bound, &ok)) : Compare(op, v, bound, &ok); n++) {
		double next = isFloat ? (double) (float) (v + step) : v + step;	/* as the program would count */

		if(n == U.maxIterations) {
			if(!U.tooLong) {
				U.tooLong = 1;
				U.tooLongLoc = st->commonst.loc;
			}
			return NULL;
		}
		copies = Append(copies, CopyWithCounter(pre, s, type, v));
		if(hasBreak)	/* i holds the value of the iteration that broke out */
			copies = Append(copies, NewSimpleAssignmentStmt(&st->commonst.loc, DupExpr(ctr), ValueNode(type, next), 0));
		copies = Append(copies, CopyWithCounter(post, s, type, next));
		v = next;
	}
	copies = Append(copies, NewSimpleAssignmentStmt(&st->commonst.loc, DupExpr(ctr), ValueNode(type, v), 0));
	if(hasBreak)
		copies = WithoutBreak(&st->commonst.loc, copies, n);
	return copies;
}

static stmt *UnrollList(stmt *st)
{
	stmt *head = NULL, *last = NULL, *next, *repl, *t;

	for(; st; st = next) {
		next = st->commonst.next;
		st->commonst.next = NULL;
		repl = st;
		switch(st->commonst.kind) {
		case FOR_STMT:
			if(U.removeContinue)
				st->forst.body = RemoveContinue(st->forst.body);
			if((t = UnrollFor(st)) != NULL) {
				repl = UnrollList(t);		/* loops inside the copies, now with the counter known */
			} else {
				st->forst.body = UnrollList(st->forst.body);
			}
			break;
		case IF_STMT:
			st->ifst.thenstmt = UnrollList(st->ifst.thenstmt);
			st->ifst.elsestmt = UnrollList(st->ifst.elsestmt);
			break;
		case WHILE_STMT:
		case DO_STMT:
			if((t = UnrollWhile(st, head)) != NULL) {
				repl = UnrollList(t);
				break;
			}
			st->whilest.body = UnrollList(U.removeContinue ? RemoveContinue(st->whilest.body) : st->whilest.body);
			break;
		case BLOCK_STMT:
			st->blockst.body = UnrollList(st->blockst.body);
			break;
		default:
			break;
		}
		if(!repl)
			continue;
		if(head)
			last->commonst.next = repl;
		else
			head = repl;
		for(last = repl; last->commonst.next; last = last->commonst.next)
			;
	}
	return head;
}

stmt *UnrollConstantLoops(stmt *list, int maxIterations, int allowBreak, int removeContinue,
						  SourceLoc *tooLongLoc)
{
	memset(&U, 0, sizeof(U));
	U.maxIterations = maxIterations;
	U.allowBreak = allowBreak;
	U.removeContinue = removeContinue;
	ScanStatements(list);
	list = UnrollList(list);
	if(U.tooLong && tooLongLoc)
		*tooLongLoc = U.tooLongLoc;
	free(U.syms);
	U.syms = NULL;
	free(U.hash);
	U.hash = NULL;
	return list;
}

/********************************* Conditions known at compile time *********************************/

/* A scalar the whole program assigns once, whose value is known at the statement looked at. */
static struct {
	UnrollSym **known;
	int nknown, maxknown;
	int changing;				/* one assigned more than once is known */
} K;

void ResetUnrollState(void)
{
	free(U.syms);
	free(K.known);
	memset(&U, 0, sizeof(U));
	memset(&K, 0, sizeof(K));
}

/* v as an int, cut towards zero; 0 if it is out of range. */
static int ToInt(double v, double *val)
{
	if(!(v > -2147483649.0 && v < 2147483648.0))
		return 0;
	*val = (int) v;
	return 1;
}

/* The value of a scalar expression made of literals, variables known here and operators on them.
   Only float, int and bool: a half or fixed value depends on how the profile rounds it. */
static int KnownValue(expr *e, double *val)
{
	UnrollSym *u;
	double a, b;
	int base, ok, isFloat;

	if(!e || !e->common.type || !IsScalar(e->common.type))
		return 0;
	base = GetBase(e->common.type);
	isFloat = IsFloatBase(base);
	if(!isFloat && base != TYPE_BASE_INT && base != TYPE_BASE_CINT && base != TYPE_BASE_BOOLEAN)
		return 0;
	switch(e->common.kind) {
	case CONST_N:
		*val = isFloat ? e->co.val[0].f : e->co.val[0].i;
		return 1;
	case SYMB_N:
		if(e->sym.op != VARIABLE_OP || (u = FindSym(e->sym.symbol, 0)) == NULL || !u->isConst)
			return 0;
		*val = u->value;
		return 1;
	case UNARY_N:
		if(!KnownValue(e->un.arg, &a))
			return 0;
		switch(e->un.op) {
		case NEG_OP: *val = -a; return 1;
		case BNOT_OP: *val = a == 0.0; return 1;
		case NOT_OP:
			if(isFloat || base == TYPE_BASE_BOOLEAN)
				return 0;
			*val = ~(int) a;
			return 1;
		case CAST_CS_OP:
			if(!isFloat && base != TYPE_BASE_BOOLEAN)
				return ToInt(a, val);
			*val = isFloat ? (float) a : a != 0.0;
			return 1;
		default: return 0;
		}
	case BINARY_N:
		if(!KnownValue(e->bin.left, &a) || !KnownValue(e->bin.right, &b))
			return 0;
		switch(e->bin.op) {
		case BAND_OP: *val = a != 0.0 && b != 0.0; return 1;
		case BOR_OP: *val = a != 0.0 || b != 0.0; return 1;
		case ADD_OP: a += b; break;
		case SUB_OP: a -= b; break;
		case MUL_OP: a *= b; break;
		case DIV_OP:
			if(b == 0.0)
				return 0;
			a /= b;
			break;
		case MOD_OP:
			if(isFloat || b == 0.0 || !ToInt(a / b, val))
				return 0;
			a -= *val * b;
			break;
		case AND_OP: case OR_OP: case XOR_OP: case SHL_OP: case SHR_OP:
			if(isFloat || base == TYPE_BASE_BOOLEAN || ((e->bin.op == SHL_OP || e->bin.op == SHR_OP) && (b < 0.0 || b > 31.0)))
				return 0;
			*val = e->bin.op == AND_OP ? (int) a & (int) b : e->bin.op == OR_OP ? (int) a | (int) b :
				   e->bin.op == XOR_OP ? (int) a ^ (int) b :
				   e->bin.op == SHL_OP ? (int) ((unsigned int) (int) a << (int) b) : (int) a >> (int) b;
			return 1;
		case EQ_OP: *val = a == b; return 1;
		case NE_OP: *val = a != b; return 1;
		default:
			ok = Compare(e->bin.op, a, b, &base);
			*val = ok;
			return base;
		}
		if(!isFloat)
			return ToInt(a, val);
		*val = (float) a;
		return 1;
	default:
		return 0;
	}
}

static expr *BoolNode(int v)
{
	return (expr *) NewBConstNode(BCONST_OP, v, TYPE_BASE_BOOLEAN);
}

static expr *IntNode(int v)
{
	return (expr *) NewIConstNode(ICONST_OP, v, TYPE_BASE_INT);
}

/* PostApplyToNodes function: bit operations of ints with a known value become it (the hardware
   has none: the program needs them to); scalar conditions with a known value become it, "true && x" and
   "false || x" x, and "c ? x : y" with c known x or y. */
static expr *ResolveCondition(expr *e, void *arg1, int arg2)
{
	double v;

	if(e->common.kind == TRINARY_N) {
		if((e->tri.op == COND_OP || e->tri.op == COND_SV_OP || e->tri.op == COND_GEN_OP) && KnownValue(e->tri.arg1, &v))
			return v != 0.0 ? e->tri.arg2 : e->tri.arg3;
		return e;
	}
	if(e->common.kind == BINARY_N && e->bin.op == ARRAY_INDEX_OP) {
		/* "int i = 1; u[i]": a fragment program's arrays have no index register */
		if(e->bin.right->common.kind != CONST_N && GetBase(e->bin.right->common.type) == TYPE_BASE_INT &&
		   KnownValue(e->bin.right, &v))
			e->bin.right = IntNode((int) v);
		return e;
	}
	if((e->common.kind == BINARY_N && (e->bin.op == AND_OP || e->bin.op == OR_OP || e->bin.op == XOR_OP ||
									   e->bin.op == SHL_OP || e->bin.op == SHR_OP)) ||
	   (e->common.kind == UNARY_N && e->un.op == NOT_OP))
		return KnownValue(e, &v) ? IntNode((int) v) : e;
	if(e->common.kind == UNARY_N && e->un.op == BNOT_OP)
		return KnownValue(e, &v) ? BoolNode(v != 0.0) : e;
	if(e->common.kind == BINARY_N && (e->bin.op == BAND_OP || e->bin.op == BOR_OP)) {
		if(KnownValue(e->bin.left, &v))
			return (v != 0.0) == (e->bin.op == BAND_OP) ? e->bin.right : BoolNode(v != 0.0);
		if(KnownValue(e->bin.right, &v))
			return (v != 0.0) == (e->bin.op == BAND_OP) ? e->bin.left : BoolNode(v != 0.0);
	}
	return e;
}

static expr *ResolveIn(expr *e)
{
	return e ? PostApplyToNodes(ResolveCondition, e, NULL, 0) : e;
}

static int SameKind(int a, int b)
{
	return a == b || (IsFloatBase(a) && IsFloatBase(b)) ||
		   ((a == TYPE_BASE_INT || a == TYPE_BASE_CINT) && (b == TYPE_BASE_INT || b == TYPE_BASE_CINT));
}

/* What a variable assigned more than once was before an assignment in e is so no more. */
static expr *ForgetAssignedNode(expr *e, void *arg1, int arg2)
{
	UnrollSym *u;
	Symbol *s;

	/* (not by HasSideEffects: a rebuilt "c += x" may have lost it) */
	if(IsAssign(e) && (s = TargetSymbol(AssignTarget(e))) != NULL && (u = FindSym(s, 0)) != NULL && u->defs != 1)
		u->isConst = 0;
	return e;
}

static void ForgetAssigned(expr *e)
{
	if(e && K.changing)
		PostApplyToNodes(ForgetAssignedNode, e, NULL, 0);
}

/* Before e is resolved: what an assignment inside of it changes may be read on either side of it. */
static void ForgetInner(expr *e)
{
	if(e && IsAssign(e) && e->common.kind == BINARY_N) {
		ForgetInner(e->bin.left);
		ForgetInner(e->bin.right);
	} else {
		ForgetAssigned(e);
	}
}

/* The same for every such variable: around an if or a loop. */
static void ForgetChanging(void)
{
	int i;

	for(i = 0; K.changing && i < U.nsyms; i++) {
		if(U.syms[i].defs != 1)
			U.syms[i].isConst = 0;
	}
	K.changing = 0;
}

/* "x = c;", c known: x is known from here on. */
static void NoteKnown(expr *e)
{
	UnrollSym *u;
	double v;

	if(!e || e->common.kind != BINARY_N || e->bin.op != ASSIGN_OP || e->bin.left->common.kind != SYMB_N ||
	   e->bin.left->sym.op != VARIABLE_OP || !IsScalar(e->bin.left->common.type) ||
	   !SameKind(GetBase(e->bin.left->common.type), GetBase(e->bin.right->common.type)) ||
	   (u = FindSym(e->bin.left->sym.symbol, 0)) == NULL || !KnownValue(e->bin.right, &v)) {
		ForgetAssigned(e);
		return;
	}
	if(u->defs != 1) {
		/* until the next assignment (ForgetAssigned), or the next if or loop */
		u->isConst = 1;
		u->value = v;
		K.changing = 1;
		return;
	}
	u->isConst = 1;
	u->value = v;
	if(K.nknown == K.maxknown) {
		K.maxknown = K.maxknown ? K.maxknown * 2 : 64;
		K.known = (UnrollSym **) realloc(K.known, K.maxknown * sizeof(UnrollSym *));
	}
	K.known[K.nknown++] = u;
}

/* What became known since there were n is so no more: behind an if or a loop it was assigned in. */
static void ForgetKnown(int n)
{
	while(K.nknown > n)
		K.known[--K.nknown]->isConst = 0;
}

static stmt *ResolveList(stmt *st);

static stmt *ResolvePart(stmt *st)
{
	int n = K.nknown;

	ForgetChanging();
	st = ResolveList(st);
	ForgetChanging();
	ForgetKnown(n);
	return st;
}

static stmt *ResolveList(stmt *st)
{
	stmt *head = NULL, *last = NULL, *next, *part;
	double v;

	for(; st; st = next) {
		next = st->commonst.next;
		switch(st->commonst.kind) {
		case EXPR_STMT:
			ForgetInner(st->exprst.exp);
			st->exprst.exp = ResolveIn(st->exprst.exp);
			NoteKnown(st->exprst.exp);
			break;
		case RETURN_STMT:
			ForgetInner(st->returnst.exp);
			st->returnst.exp = ResolveIn(st->returnst.exp);
			break;
		case DISCARD_STMT:
			ForgetInner(st->discardst.cond);
			st->discardst.cond = ResolveIn(st->discardst.cond);
			break;
		case IF_STMT:
			ForgetInner(st->ifst.cond);
			st->ifst.cond = ResolveIn(st->ifst.cond);
			if(KnownValue(st->ifst.cond, &v)) {
				part = v != 0.0 ? st->ifst.thenstmt : st->ifst.elsestmt;
				if(!HasJump(part, BREAK_STMT) && !HasJump(part, CONTINUE_STMT)) {
					/* the part that runs takes the if's place; it is looked at next */
					if(part) {
						stmt *end = part;

						while(end->commonst.next)
							end = end->commonst.next;
						end->commonst.next = next;
						next = part;
					}
					continue;
				}
				if(v != 0.0)
					st->ifst.elsestmt = NULL;
				else
					st->ifst.thenstmt = NULL;
			}
			st->ifst.thenstmt = ResolvePart(st->ifst.thenstmt);
			st->ifst.elsestmt = ResolvePart(st->ifst.elsestmt);
			break;
		case WHILE_STMT:
		case DO_STMT:
			ForgetChanging();
			st->whilest.cond = ResolveIn(st->whilest.cond);
			st->whilest.body = ResolvePart(st->whilest.body);
			break;
		case FOR_STMT:
			st->forst.init = ResolveList(st->forst.init);
			ForgetChanging();
			st->forst.cond = ResolveIn(st->forst.cond);
			st->forst.body = ResolvePart(st->forst.body);
			st->forst.step = ResolvePart(st->forst.step);
			break;
		case BLOCK_STMT:
			st->blockst.body = ResolveList(st->blockst.body);
			break;
		default:
			break;
		}
		if(head)
			last->commonst.next = st;
		else
			head = st;
		last = st;
		st->commonst.next = NULL;
	}
	return head;
}

stmt *RemoveDeadBranches(stmt *list)
{
	int i;

	memset(&U, 0, sizeof(U));
	memset(&K, 0, sizeof(K));
	ScanStatements(list);
	for(i = 0; i < U.nsyms; i++)
		U.syms[i].isConst = 0;		/* known from its assignment on only */
	list = ResolveList(list);
	free(K.known);
	K.known = NULL;
	free(U.syms);
	U.syms = NULL;
	free(U.hash);
	U.hash = NULL;
	return list;
}
