/*
 * unroll.h
 *
 * Unrolling of for loops with a trip count known at compile time, and conditions known then (see
 * unroll.c).
 */

#ifndef UNROLL_H_
#define UNROLL_H_

/*
 * Returns the statement list with every countable for loop of at most maxIterations iterations
 * unrolled. If a countable loop runs longer, it is kept and *tooLongLoc (if not NULL) receives its
 * position; its line stays 0 otherwise.
 */
stmt *UnrollConstantLoops(stmt *list, int maxIterations, int allowBreak, int removeContinue,
						  SourceLoc *tooLongLoc);

/*
 * Resolves conditions whose value is known at compile time, through variables assigned once
 * ("static const bool b = !a;"): an if keeps only the part that runs, "c ? x : y" becomes x or y.
 */
stmt *RemoveDeadBranches(stmt *list);

/* Frees what either of them left when the compilation ended in it (out of memory). */
void ResetUnrollState(void);

#endif /* UNROLL_H_ */
