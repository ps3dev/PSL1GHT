/*
 * unroll.h
 *
 * Unrolling of for loops with a trip count known at compile time (see unroll.c).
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

#endif /* UNROLL_H_ */
