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
// tokens.h
//

#if !defined(__TOKENS_H)
#define __TOKENS_H 1

#define EOF_SY (-1)

typedef struct TokenBlock_Rec TokenBlock;

typedef struct TokenStream_Rec {
    struct TokenStream_Rec *next;
    char *name;
    TokenBlock *head;
    TokenBlock *current;
} TokenStream;

struct TokenBlock_Rec {
    TokenBlock *next;
    int current;
    int count;
    int max;
    unsigned char *data;
};

extern TokenStream stdlib_cg_stream;

/*
 * The library's chunks, as TokenizeInput splits it (stdlib.c): each a declaration or a
 * preprocessor line, bytes start..start+size of the token data, with lines newlines. always: 0
 * fed where a name it is filed under (stdlib_cg_names) is needed, 1 fed always, 2 fed always but
 * what it reads needed only where a name it is filed under is. It reads the names
 * stdlib_cg_refs[firstRef..firstRef+numRefs) (indices of stdlib_cg_names).
 */
typedef struct StdlibChunk {
    int start, size, lines, always, firstRef, numRefs;
} StdlibChunk;

/* A name chunks of the library are filed under (a function, type, macro), its chunks
   stdlib_cg_namechunks[first..first+num); sorted by name. */
typedef struct StdlibName {
    const char *name;
    int first, num;
} StdlibName;

extern const unsigned short stdlib_cg_refs[], stdlib_cg_namechunks[];
extern const StdlibChunk stdlib_cg_chunks[];
extern const StdlibName stdlib_cg_names[];
extern const int stdlib_cg_numchunks, stdlib_cg_numnames;

int InitTokenStreams(CgStruct *Cg);

TokenStream *NewTokenStream(const char *name);
void DeleteTokenStream(TokenStream *pTok); 
void RecordToken(TokenStream *pTok, int token);
void RewindTokenStream(TokenStream *pTok);
int ReadToken(TokenStream *pTok);
int ReadFromTokenStream(TokenStream *pTok, int name, int (*final)(CgStruct *));
void UngetToken(int);

#if defined(CGC_ENABLE_TOOLS)

void TokenizeInput(void);
void DumpTokenStream(FILE *, TokenStream *);

#endif // defined(CGC_ENABLE_TOOLS)

#endif // !defined(__TOKENS_H)
