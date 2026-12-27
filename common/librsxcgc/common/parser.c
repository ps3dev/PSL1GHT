/* A Bison parser, made by GNU Bison 3.8.2.  */

/* Bison implementation for Yacc-like parsers in C

   Copyright (C) 1984, 1989-1990, 2000-2015, 2018-2021 Free Software Foundation,
   Inc.

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <https://www.gnu.org/licenses/>.  */

/* As a special exception, you may create a larger work that contains
   part or all of the Bison parser skeleton and distribute that work
   under terms of your choice, so long as that work isn't itself a
   parser generator using the skeleton or a modified version thereof
   as a parser skeleton.  Alternatively, if you modify or redistribute
   the parser skeleton itself, you may (at your option) remove this
   special exception, which will cause the skeleton and the resulting
   Bison output files to be licensed under the GNU General Public
   License without this special exception.

   This special exception was added by the Free Software Foundation in
   version 2.2 of Bison.  */

/* C LALR(1) parser skeleton written by Richard Stallman, by
   simplifying the original so-called "semantic" parser.  */

/* DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual,
   especially those whose name start with YY_ or yy_.  They are
   private implementation details that can be changed or removed.  */

/* All symbols defined below should begin with yy or YY, to avoid
   infringing on user name space.  This should be done even for local
   variables, as they might otherwise be expanded by user macros.
   There are some unavoidable exceptions within include files to
   define necessary library symbols; they are noted "INFRINGES ON
   USER NAME SPACE" below.  */

/* Identify Bison output, and Bison version.  */
#define YYBISON 30802

/* Bison version string.  */
#define YYBISON_VERSION "3.8.2"

/* Skeleton name.  */
#define YYSKELETON_NAME "yacc.c"

/* Pure parsers.  */
#define YYPURE 0

/* Push parsers.  */
#define YYPUSH 0

/* Pull parsers.  */
#define YYPULL 1




/* First part of user prologue.  */
#line 1 "parser.y"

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

#include <stdio.h>
#include <stdlib.h>

#define NO_PARSER 1
#include "slglobals.h"


#line 124 "parser.c"

# ifndef YY_CAST
#  ifdef __cplusplus
#   define YY_CAST(Type, Val) static_cast<Type> (Val)
#   define YY_REINTERPRET_CAST(Type, Val) reinterpret_cast<Type> (Val)
#  else
#   define YY_CAST(Type, Val) ((Type) (Val))
#   define YY_REINTERPRET_CAST(Type, Val) ((Type) (Val))
#  endif
# endif
# ifndef YY_NULLPTR
#  if defined __cplusplus
#   if 201103L <= __cplusplus
#    define YY_NULLPTR nullptr
#   else
#    define YY_NULLPTR 0
#   endif
#  else
#   define YY_NULLPTR ((void*)0)
#  endif
# endif

#include "parser.h"
/* Symbol kind.  */
enum yysymbol_kind_t
{
  YYSYMBOL_YYEMPTY = -2,
  YYSYMBOL_YYEOF = 0,                      /* "end of file"  */
  YYSYMBOL_YYerror = 1,                    /* error  */
  YYSYMBOL_YYUNDEF = 2,                    /* "invalid token"  */
  YYSYMBOL_AND_SY = 3,                     /* AND_SY  */
  YYSYMBOL_ASM_SY = 4,                     /* ASM_SY  */
  YYSYMBOL_ASSIGNMINUS_SY = 5,             /* ASSIGNMINUS_SY  */
  YYSYMBOL_ASSIGNMOD_SY = 6,               /* ASSIGNMOD_SY  */
  YYSYMBOL_ASSIGNPLUS_SY = 7,              /* ASSIGNPLUS_SY  */
  YYSYMBOL_ASSIGNSLASH_SY = 8,             /* ASSIGNSLASH_SY  */
  YYSYMBOL_ASSIGNSTAR_SY = 9,              /* ASSIGNSTAR_SY  */
  YYSYMBOL_BOOLEAN_SY = 10,                /* BOOLEAN_SY  */
  YYSYMBOL_BREAK_SY = 11,                  /* BREAK_SY  */
  YYSYMBOL_CASE_SY = 12,                   /* CASE_SY  */
  YYSYMBOL_CFLOATCONST_SY = 13,            /* CFLOATCONST_SY  */
  YYSYMBOL_COLONCOLON_SY = 14,             /* COLONCOLON_SY  */
  YYSYMBOL_CONST_SY = 15,                  /* CONST_SY  */
  YYSYMBOL_CONTINUE_SY = 16,               /* CONTINUE_SY  */
  YYSYMBOL_DEFAULT_SY = 17,                /* DEFAULT_SY  */
  YYSYMBOL_DISCARD_SY = 18,                /* DISCARD_SY  */
  YYSYMBOL_DO_SY = 19,                     /* DO_SY  */
  YYSYMBOL_EQ_SY = 20,                     /* EQ_SY  */
  YYSYMBOL_ELSE_SY = 21,                   /* ELSE_SY  */
  YYSYMBOL_ERROR_SY = 22,                  /* ERROR_SY  */
  YYSYMBOL_EXTERN_SY = 23,                 /* EXTERN_SY  */
  YYSYMBOL_FLOAT_SY = 24,                  /* FLOAT_SY  */
  YYSYMBOL_FLOATCONST_SY = 25,             /* FLOATCONST_SY  */
  YYSYMBOL_FLOATHCONST_SY = 26,            /* FLOATHCONST_SY  */
  YYSYMBOL_FLOATXCONST_SY = 27,            /* FLOATXCONST_SY  */
  YYSYMBOL_FOR_SY = 28,                    /* FOR_SY  */
  YYSYMBOL_GE_SY = 29,                     /* GE_SY  */
  YYSYMBOL_GG_SY = 30,                     /* GG_SY  */
  YYSYMBOL_GOTO_SY = 31,                   /* GOTO_SY  */
  YYSYMBOL_IDENT_SY = 32,                  /* IDENT_SY  */
  YYSYMBOL_IF_SY = 33,                     /* IF_SY  */
  YYSYMBOL_IN_SY = 34,                     /* IN_SY  */
  YYSYMBOL_INLINE_SY = 35,                 /* INLINE_SY  */
  YYSYMBOL_INOUT_SY = 36,                  /* INOUT_SY  */
  YYSYMBOL_INT_SY = 37,                    /* INT_SY  */
  YYSYMBOL_INTCONST_SY = 38,               /* INTCONST_SY  */
  YYSYMBOL_INTERNAL_SY = 39,               /* INTERNAL_SY  */
  YYSYMBOL_LE_SY = 40,                     /* LE_SY  */
  YYSYMBOL_LL_SY = 41,                     /* LL_SY  */
  YYSYMBOL_MINUSMINUS_SY = 42,             /* MINUSMINUS_SY  */
  YYSYMBOL_NE_SY = 43,                     /* NE_SY  */
  YYSYMBOL_OR_SY = 44,                     /* OR_SY  */
  YYSYMBOL_OUT_SY = 45,                    /* OUT_SY  */
  YYSYMBOL_PACKED_SY = 46,                 /* PACKED_SY  */
  YYSYMBOL_PLUSPLUS_SY = 47,               /* PLUSPLUS_SY  */
  YYSYMBOL_REGISTER_SY = 48,               /* REGISTER_SY  */
  YYSYMBOL_RETURN_SY = 49,                 /* RETURN_SY  */
  YYSYMBOL_ROW_MAJOR_SY = 50,              /* ROW_MAJOR_SY  */
  YYSYMBOL_COLUMN_MAJOR_SY = 51,           /* COLUMN_MAJOR_SY  */
  YYSYMBOL_STATIC_SY = 52,                 /* STATIC_SY  */
  YYSYMBOL_STRCONST_SY = 53,               /* STRCONST_SY  */
  YYSYMBOL_STRUCT_SY = 54,                 /* STRUCT_SY  */
  YYSYMBOL_SWITCH_SY = 55,                 /* SWITCH_SY  */
  YYSYMBOL_TEXOBJ_SY = 56,                 /* TEXOBJ_SY  */
  YYSYMBOL_INTERFACE_SY = 57,              /* INTERFACE_SY  */
  YYSYMBOL_THIS_SY = 58,                   /* THIS_SY  */
  YYSYMBOL_TYPEDEF_SY = 59,                /* TYPEDEF_SY  */
  YYSYMBOL_TYPEIDENT_SY = 60,              /* TYPEIDENT_SY  */
  YYSYMBOL_UNIFORM_SY = 61,                /* UNIFORM_SY  */
  YYSYMBOL_UNSIGNED_SY = 62,               /* UNSIGNED_SY  */
  YYSYMBOL_VARYING_SY = 63,                /* VARYING_SY  */
  YYSYMBOL_VOID_SY = 64,                   /* VOID_SY  */
  YYSYMBOL_WHILE_SY = 65,                  /* WHILE_SY  */
  YYSYMBOL_FIRST_USER_TOKEN_SY = 66,       /* FIRST_USER_TOKEN_SY  */
  YYSYMBOL_67_ = 67,                       /* ';'  */
  YYSYMBOL_68_ = 68,                       /* ','  */
  YYSYMBOL_69_ = 69,                       /* '='  */
  YYSYMBOL_70_ = 70,                       /* '}'  */
  YYSYMBOL_71_ = 71,                       /* ':'  */
  YYSYMBOL_72_ = 72,                       /* '<'  */
  YYSYMBOL_73_ = 73,                       /* '>'  */
  YYSYMBOL_74_ = 74,                       /* '('  */
  YYSYMBOL_75_ = 75,                       /* ')'  */
  YYSYMBOL_76_ = 76,                       /* '['  */
  YYSYMBOL_77_ = 77,                       /* ']'  */
  YYSYMBOL_78_ = 78,                       /* '{'  */
  YYSYMBOL_79_ = 79,                       /* '.'  */
  YYSYMBOL_80_ = 80,                       /* '+'  */
  YYSYMBOL_81_ = 81,                       /* '-'  */
  YYSYMBOL_82_ = 82,                       /* '!'  */
  YYSYMBOL_83_ = 83,                       /* '~'  */
  YYSYMBOL_84_ = 84,                       /* '*'  */
  YYSYMBOL_85_ = 85,                       /* '/'  */
  YYSYMBOL_86_ = 86,                       /* '%'  */
  YYSYMBOL_87_ = 87,                       /* '&'  */
  YYSYMBOL_88_ = 88,                       /* '^'  */
  YYSYMBOL_89_ = 89,                       /* '|'  */
  YYSYMBOL_90_ = 90,                       /* '?'  */
  YYSYMBOL_YYACCEPT = 91,                  /* $accept  */
  YYSYMBOL_compilation_unit = 92,          /* compilation_unit  */
  YYSYMBOL_external_declaration = 93,      /* external_declaration  */
  YYSYMBOL_declaration = 94,               /* declaration  */
  YYSYMBOL_abstract_declaration = 95,      /* abstract_declaration  */
  YYSYMBOL_declaration_specifiers = 96,    /* declaration_specifiers  */
  YYSYMBOL_abstract_declaration_specifiers = 97, /* abstract_declaration_specifiers  */
  YYSYMBOL_abstract_declaration_specifiers2 = 98, /* abstract_declaration_specifiers2  */
  YYSYMBOL_init_declarator_list = 99,      /* init_declarator_list  */
  YYSYMBOL_init_declarator = 100,          /* init_declarator  */
  YYSYMBOL_type_specifier = 101,           /* type_specifier  */
  YYSYMBOL_type_qualifier = 102,           /* type_qualifier  */
  YYSYMBOL_type_domain = 103,              /* type_domain  */
  YYSYMBOL_storage_class = 104,            /* storage_class  */
  YYSYMBOL_function_specifier = 105,       /* function_specifier  */
  YYSYMBOL_in_out = 106,                   /* in_out  */
  YYSYMBOL_struct_or_connector_specifier = 107, /* struct_or_connector_specifier  */
  YYSYMBOL_struct_compound_header = 108,   /* struct_compound_header  */
  YYSYMBOL_struct_or_connector_header = 109, /* struct_or_connector_header  */
  YYSYMBOL_struct_identifier = 110,        /* struct_identifier  */
  YYSYMBOL_untagged_struct_header = 111,   /* untagged_struct_header  */
  YYSYMBOL_struct_declaration_list = 112,  /* struct_declaration_list  */
  YYSYMBOL_struct_declaration = 113,       /* struct_declaration  */
  YYSYMBOL_annotation = 114,               /* annotation  */
  YYSYMBOL_115_1 = 115,                    /* $@1  */
  YYSYMBOL_annotation_decl_list = 116,     /* annotation_decl_list  */
  YYSYMBOL_annotation_string = 117,        /* annotation_string  */
  YYSYMBOL_declarator = 118,               /* declarator  */
  YYSYMBOL_semantic_declarator = 119,      /* semantic_declarator  */
  YYSYMBOL_basic_declarator = 120,         /* basic_declarator  */
  YYSYMBOL_array_size = 121,               /* array_size  */
  YYSYMBOL_function_decl_header = 122,     /* function_decl_header  */
  YYSYMBOL_abstract_declarator = 123,      /* abstract_declarator  */
  YYSYMBOL_parameter_list = 124,           /* parameter_list  */
  YYSYMBOL_parameter_declaration = 125,    /* parameter_declaration  */
  YYSYMBOL_abstract_parameter_list = 126,  /* abstract_parameter_list  */
  YYSYMBOL_non_empty_abstract_parameter_list = 127, /* non_empty_abstract_parameter_list  */
  YYSYMBOL_initializer = 128,              /* initializer  */
  YYSYMBOL_initializer_list = 129,         /* initializer_list  */
  YYSYMBOL_variable = 130,                 /* variable  */
  YYSYMBOL_basic_variable = 131,           /* basic_variable  */
  YYSYMBOL_primary_expression = 132,       /* primary_expression  */
  YYSYMBOL_postfix_expression = 133,       /* postfix_expression  */
  YYSYMBOL_actual_argument_list = 134,     /* actual_argument_list  */
  YYSYMBOL_non_empty_argument_list = 135,  /* non_empty_argument_list  */
  YYSYMBOL_comma_expression = 136,         /* comma_expression  */
  YYSYMBOL_expression_list = 137,          /* expression_list  */
  YYSYMBOL_unary_expression = 138,         /* unary_expression  */
  YYSYMBOL_cast_expression = 139,          /* cast_expression  */
  YYSYMBOL_multiplicative_expression = 140, /* multiplicative_expression  */
  YYSYMBOL_additive_expression = 141,      /* additive_expression  */
  YYSYMBOL_shift_expression = 142,         /* shift_expression  */
  YYSYMBOL_relational_expression = 143,    /* relational_expression  */
  YYSYMBOL_equality_expression = 144,      /* equality_expression  */
  YYSYMBOL_AND_expression = 145,           /* AND_expression  */
  YYSYMBOL_exclusive_OR_expression = 146,  /* exclusive_OR_expression  */
  YYSYMBOL_inclusive_OR_expression = 147,  /* inclusive_OR_expression  */
  YYSYMBOL_logical_AND_expression = 148,   /* logical_AND_expression  */
  YYSYMBOL_logical_OR_expression = 149,    /* logical_OR_expression  */
  YYSYMBOL_conditional_expression = 150,   /* conditional_expression  */
  YYSYMBOL_conditional_test = 151,         /* conditional_test  */
  YYSYMBOL_expression = 152,               /* expression  */
  YYSYMBOL_function_definition = 153,      /* function_definition  */
  YYSYMBOL_function_definition_header = 154, /* function_definition_header  */
  YYSYMBOL_statement = 155,                /* statement  */
  YYSYMBOL_balanced_statement = 156,       /* balanced_statement  */
  YYSYMBOL_dangling_statement = 157,       /* dangling_statement  */
  YYSYMBOL_statement_attribute = 158,      /* statement_attribute  */
  YYSYMBOL_discard_statement = 159,        /* discard_statement  */
  YYSYMBOL_jump_statement = 160,           /* jump_statement  */
  YYSYMBOL_if_statement = 161,             /* if_statement  */
  YYSYMBOL_dangling_if = 162,              /* dangling_if  */
  YYSYMBOL_if_header = 163,                /* if_header  */
  YYSYMBOL_compound_statement = 164,       /* compound_statement  */
  YYSYMBOL_compound_header = 165,          /* compound_header  */
  YYSYMBOL_compound_tail = 166,            /* compound_tail  */
  YYSYMBOL_block_item_list = 167,          /* block_item_list  */
  YYSYMBOL_block_item = 168,               /* block_item  */
  YYSYMBOL_expression_statement = 169,     /* expression_statement  */
  YYSYMBOL_expression_statement2 = 170,    /* expression_statement2  */
  YYSYMBOL_iteration_statement = 171,      /* iteration_statement  */
  YYSYMBOL_dangling_iteration = 172,       /* dangling_iteration  */
  YYSYMBOL_for_header = 173,               /* for_header  */
  YYSYMBOL_for_init_opt = 174,             /* for_init_opt  */
  YYSYMBOL_boolean_scalar_expression = 175, /* boolean_scalar_expression  */
  YYSYMBOL_for_expression_opt = 176,       /* for_expression_opt  */
  YYSYMBOL_for_expression = 177,           /* for_expression  */
  YYSYMBOL_boolean_expression_opt = 178,   /* boolean_expression_opt  */
  YYSYMBOL_return_statement = 179,         /* return_statement  */
  YYSYMBOL_member_identifier = 180,        /* member_identifier  */
  YYSYMBOL_scope_identifier = 181,         /* scope_identifier  */
  YYSYMBOL_semantics_identifier = 182,     /* semantics_identifier  */
  YYSYMBOL_type_identifier = 183,          /* type_identifier  */
  YYSYMBOL_variable_identifier = 184,      /* variable_identifier  */
  YYSYMBOL_identifier = 185,               /* identifier  */
  YYSYMBOL_constant = 186                  /* constant  */
};
typedef enum yysymbol_kind_t yysymbol_kind_t;




#ifdef short
# undef short
#endif

/* On compilers that do not define __PTRDIFF_MAX__ etc., make sure
   <limits.h> and (if available) <stdint.h> are included
   so that the code can choose integer types of a good width.  */

#ifndef __PTRDIFF_MAX__
# include <limits.h> /* INFRINGES ON USER NAME SPACE */
# if defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stdint.h> /* INFRINGES ON USER NAME SPACE */
#  define YY_STDINT_H
# endif
#endif

/* Narrow types that promote to a signed type and that can represent a
   signed or unsigned integer of at least N bits.  In tables they can
   save space and decrease cache pressure.  Promoting to a signed type
   helps avoid bugs in integer arithmetic.  */

#ifdef __INT_LEAST8_MAX__
typedef __INT_LEAST8_TYPE__ yytype_int8;
#elif defined YY_STDINT_H
typedef int_least8_t yytype_int8;
#else
typedef signed char yytype_int8;
#endif

#ifdef __INT_LEAST16_MAX__
typedef __INT_LEAST16_TYPE__ yytype_int16;
#elif defined YY_STDINT_H
typedef int_least16_t yytype_int16;
#else
typedef short yytype_int16;
#endif

/* Work around bug in HP-UX 11.23, which defines these macros
   incorrectly for preprocessor constants.  This workaround can likely
   be removed in 2023, as HPE has promised support for HP-UX 11.23
   (aka HP-UX 11i v2) only through the end of 2022; see Table 2 of
   <https://h20195.www2.hpe.com/V2/getpdf.aspx/4AA4-7673ENW.pdf>.  */
#ifdef __hpux
# undef UINT_LEAST8_MAX
# undef UINT_LEAST16_MAX
# define UINT_LEAST8_MAX 255
# define UINT_LEAST16_MAX 65535
#endif

#if defined __UINT_LEAST8_MAX__ && __UINT_LEAST8_MAX__ <= __INT_MAX__
typedef __UINT_LEAST8_TYPE__ yytype_uint8;
#elif (!defined __UINT_LEAST8_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST8_MAX <= INT_MAX)
typedef uint_least8_t yytype_uint8;
#elif !defined __UINT_LEAST8_MAX__ && UCHAR_MAX <= INT_MAX
typedef unsigned char yytype_uint8;
#else
typedef short yytype_uint8;
#endif

#if defined __UINT_LEAST16_MAX__ && __UINT_LEAST16_MAX__ <= __INT_MAX__
typedef __UINT_LEAST16_TYPE__ yytype_uint16;
#elif (!defined __UINT_LEAST16_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST16_MAX <= INT_MAX)
typedef uint_least16_t yytype_uint16;
#elif !defined __UINT_LEAST16_MAX__ && USHRT_MAX <= INT_MAX
typedef unsigned short yytype_uint16;
#else
typedef int yytype_uint16;
#endif

#ifndef YYPTRDIFF_T
# if defined __PTRDIFF_TYPE__ && defined __PTRDIFF_MAX__
#  define YYPTRDIFF_T __PTRDIFF_TYPE__
#  define YYPTRDIFF_MAXIMUM __PTRDIFF_MAX__
# elif defined PTRDIFF_MAX
#  ifndef ptrdiff_t
#   include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  endif
#  define YYPTRDIFF_T ptrdiff_t
#  define YYPTRDIFF_MAXIMUM PTRDIFF_MAX
# else
#  define YYPTRDIFF_T long
#  define YYPTRDIFF_MAXIMUM LONG_MAX
# endif
#endif

#ifndef YYSIZE_T
# ifdef __SIZE_TYPE__
#  define YYSIZE_T __SIZE_TYPE__
# elif defined size_t
#  define YYSIZE_T size_t
# elif defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  define YYSIZE_T size_t
# else
#  define YYSIZE_T unsigned
# endif
#endif

#define YYSIZE_MAXIMUM                                  \
  YY_CAST (YYPTRDIFF_T,                                 \
           (YYPTRDIFF_MAXIMUM < YY_CAST (YYSIZE_T, -1)  \
            ? YYPTRDIFF_MAXIMUM                         \
            : YY_CAST (YYSIZE_T, -1)))

#define YYSIZEOF(X) YY_CAST (YYPTRDIFF_T, sizeof (X))


/* Stored state numbers (used for stacks). */
typedef yytype_int16 yy_state_t;

/* State numbers in computations.  */
typedef int yy_state_fast_t;

#ifndef YY_
# if defined YYENABLE_NLS && YYENABLE_NLS
#  if ENABLE_NLS
#   include <libintl.h> /* INFRINGES ON USER NAME SPACE */
#   define YY_(Msgid) dgettext ("bison-runtime", Msgid)
#  endif
# endif
# ifndef YY_
#  define YY_(Msgid) Msgid
# endif
#endif


#ifndef YY_ATTRIBUTE_PURE
# if defined __GNUC__ && 2 < __GNUC__ + (96 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_PURE __attribute__ ((__pure__))
# else
#  define YY_ATTRIBUTE_PURE
# endif
#endif

#ifndef YY_ATTRIBUTE_UNUSED
# if defined __GNUC__ && 2 < __GNUC__ + (7 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_UNUSED __attribute__ ((__unused__))
# else
#  define YY_ATTRIBUTE_UNUSED
# endif
#endif

/* Suppress unused-variable warnings by "using" E.  */
#if ! defined lint || defined __GNUC__
# define YY_USE(E) ((void) (E))
#else
# define YY_USE(E) /* empty */
#endif

/* Suppress an incorrect diagnostic about yylval being uninitialized.  */
#if defined __GNUC__ && ! defined __ICC && 406 <= __GNUC__ * 100 + __GNUC_MINOR__
# if __GNUC__ * 100 + __GNUC_MINOR__ < 407
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")
# else
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")              \
    _Pragma ("GCC diagnostic ignored \"-Wmaybe-uninitialized\"")
# endif
# define YY_IGNORE_MAYBE_UNINITIALIZED_END      \
    _Pragma ("GCC diagnostic pop")
#else
# define YY_INITIAL_VALUE(Value) Value
#endif
#ifndef YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_END
#endif
#ifndef YY_INITIAL_VALUE
# define YY_INITIAL_VALUE(Value) /* Nothing. */
#endif

#if defined __cplusplus && defined __GNUC__ && ! defined __ICC && 6 <= __GNUC__
# define YY_IGNORE_USELESS_CAST_BEGIN                          \
    _Pragma ("GCC diagnostic push")                            \
    _Pragma ("GCC diagnostic ignored \"-Wuseless-cast\"")
# define YY_IGNORE_USELESS_CAST_END            \
    _Pragma ("GCC diagnostic pop")
#endif
#ifndef YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_END
#endif


#define YY_ASSERT(E) ((void) (0 && (E)))

#if !defined yyoverflow

/* The parser invokes alloca or malloc; define the necessary symbols.  */

# ifdef YYSTACK_USE_ALLOCA
#  if YYSTACK_USE_ALLOCA
#   ifdef __GNUC__
#    define YYSTACK_ALLOC __builtin_alloca
#   elif defined __BUILTIN_VA_ARG_INCR
#    include <alloca.h> /* INFRINGES ON USER NAME SPACE */
#   elif defined _AIX
#    define YYSTACK_ALLOC __alloca
#   elif defined _MSC_VER
#    include <malloc.h> /* INFRINGES ON USER NAME SPACE */
#    define alloca _alloca
#   else
#    define YYSTACK_ALLOC alloca
#    if ! defined _ALLOCA_H && ! defined EXIT_SUCCESS
#     include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
      /* Use EXIT_SUCCESS as a witness for stdlib.h.  */
#     ifndef EXIT_SUCCESS
#      define EXIT_SUCCESS 0
#     endif
#    endif
#   endif
#  endif
# endif

# ifdef YYSTACK_ALLOC
   /* Pacify GCC's 'empty if-body' warning.  */
#  define YYSTACK_FREE(Ptr) do { /* empty */; } while (0)
#  ifndef YYSTACK_ALLOC_MAXIMUM
    /* The OS might guarantee only one guard page at the bottom of the stack,
       and a page size can be as small as 4096 bytes.  So we cannot safely
       invoke alloca (N) if N exceeds 4096.  Use a slightly smaller number
       to allow for a few compiler-allocated temporary stack slots.  */
#   define YYSTACK_ALLOC_MAXIMUM 4032 /* reasonable circa 2006 */
#  endif
# else
#  define YYSTACK_ALLOC YYMALLOC
#  define YYSTACK_FREE YYFREE
#  ifndef YYSTACK_ALLOC_MAXIMUM
#   define YYSTACK_ALLOC_MAXIMUM YYSIZE_MAXIMUM
#  endif
#  if (defined __cplusplus && ! defined EXIT_SUCCESS \
       && ! ((defined YYMALLOC || defined malloc) \
             && (defined YYFREE || defined free)))
#   include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
#   ifndef EXIT_SUCCESS
#    define EXIT_SUCCESS 0
#   endif
#  endif
#  ifndef YYMALLOC
#   define YYMALLOC malloc
#   if ! defined malloc && ! defined EXIT_SUCCESS
void *malloc (YYSIZE_T); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
#  ifndef YYFREE
#   define YYFREE free
#   if ! defined free && ! defined EXIT_SUCCESS
void free (void *); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
# endif
#endif /* !defined yyoverflow */

#if (! defined yyoverflow \
     && (! defined __cplusplus \
         || (defined YYSTYPE_IS_TRIVIAL && YYSTYPE_IS_TRIVIAL)))

/* A type that is properly aligned for any stack member.  */
union yyalloc
{
  yy_state_t yyss_alloc;
  YYSTYPE yyvs_alloc;
};

/* The size of the maximum gap between one aligned stack and the next.  */
# define YYSTACK_GAP_MAXIMUM (YYSIZEOF (union yyalloc) - 1)

/* The size of an array large to enough to hold all stacks, each with
   N elements.  */
# define YYSTACK_BYTES(N) \
     ((N) * (YYSIZEOF (yy_state_t) + YYSIZEOF (YYSTYPE)) \
      + YYSTACK_GAP_MAXIMUM)

# define YYCOPY_NEEDED 1

/* Relocate STACK from its old location to the new one.  The
   local variables YYSIZE and YYSTACKSIZE give the old and new number of
   elements in the stack, and YYPTR gives the new location of the
   stack.  Advance YYPTR to a properly aligned location for the next
   stack.  */
# define YYSTACK_RELOCATE(Stack_alloc, Stack)                           \
    do                                                                  \
      {                                                                 \
        YYPTRDIFF_T yynewbytes;                                         \
        YYCOPY (&yyptr->Stack_alloc, Stack, yysize);                    \
        Stack = &yyptr->Stack_alloc;                                    \
        yynewbytes = yystacksize * YYSIZEOF (*Stack) + YYSTACK_GAP_MAXIMUM; \
        yyptr += yynewbytes / YYSIZEOF (*yyptr);                        \
      }                                                                 \
    while (0)

#endif

#if defined YYCOPY_NEEDED && YYCOPY_NEEDED
/* Copy COUNT objects from SRC to DST.  The source and destination do
   not overlap.  */
# ifndef YYCOPY
#  if defined __GNUC__ && 1 < __GNUC__
#   define YYCOPY(Dst, Src, Count) \
      __builtin_memcpy (Dst, Src, YY_CAST (YYSIZE_T, (Count)) * sizeof (*(Src)))
#  else
#   define YYCOPY(Dst, Src, Count)              \
      do                                        \
        {                                       \
          YYPTRDIFF_T yyi;                      \
          for (yyi = 0; yyi < (Count); yyi++)   \
            (Dst)[yyi] = (Src)[yyi];            \
        }                                       \
      while (0)
#  endif
# endif
#endif /* !YYCOPY_NEEDED */

/* YYFINAL -- State number of the termination state.  */
#define YYFINAL  54
/* YYLAST -- Last index in YYTABLE.  */
#define YYLAST   1867

/* YYNTOKENS -- Number of terminals.  */
#define YYNTOKENS  91
/* YYNNTS -- Number of nonterminals.  */
#define YYNNTS  96
/* YYNRULES -- Number of rules.  */
#define YYNRULES  240
/* YYNSTATES -- Number of states.  */
#define YYNSTATES  392

/* YYMAXUTOK -- Last valid token kind.  */
#define YYMAXUTOK   321


/* YYTRANSLATE(TOKEN-NUM) -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex, with out-of-bounds checking.  */
#define YYTRANSLATE(YYX)                                \
  (0 <= (YYX) && (YYX) <= YYMAXUTOK                     \
   ? YY_CAST (yysymbol_kind_t, yytranslate[YYX])        \
   : YYSYMBOL_YYUNDEF)

/* YYTRANSLATE[TOKEN-NUM] -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex.  */
static const yytype_int8 yytranslate[] =
{
       0,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,    82,     2,     2,     2,    86,    87,     2,
      74,    75,    84,    80,    68,    81,    79,    85,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,    71,    67,
      72,    69,    73,    90,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,    76,     2,    77,    88,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,    78,    89,    70,    83,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     1,     2,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,    13,    14,
      15,    16,    17,    18,    19,    20,    21,    22,    23,    24,
      25,    26,    27,    28,    29,    30,    31,    32,    33,    34,
      35,    36,    37,    38,    39,    40,    41,    42,    43,    44,
      45,    46,    47,    48,    49,    50,    51,    52,    53,    54,
      55,    56,    57,    58,    59,    60,    61,    62,    63,    64,
      65,    66
};

#if YYDEBUG
/* YYRLINE[YYN] -- Source line where rule number YYN was defined.  */
static const yytype_int16 yyrline[] =
{
       0,   255,   255,   256,   263,   265,   266,   270,   272,   274,
     278,   285,   287,   292,   294,   296,   298,   300,   302,   304,
     309,   311,   313,   315,   317,   319,   321,   325,   327,   331,
     333,   341,   343,   345,   351,   353,   355,   357,   359,   361,
     363,   375,   377,   379,   387,   395,   397,   405,   407,   415,
     417,   419,   428,   430,   432,   436,   446,   448,   450,   452,
     456,   457,   460,   464,   465,   468,   470,   489,   489,   494,
     495,   496,   500,   501,   508,   510,   514,   516,   518,   522,
     524,   526,   528,   530,   532,   534,   538,   542,   547,   548,
     550,   567,   569,   573,   575,   580,   581,   584,   590,   603,
     605,   607,   611,   613,   625,   627,   631,   639,   640,   641,
     643,   645,   647,   649,   657,   658,   660,   662,   664,   666,
     671,   672,   675,   677,   682,   684,   688,   690,   698,   699,
     701,   703,   705,   707,   709,   717,   721,   729,   730,   732,
     734,   742,   743,   745,   753,   754,   756,   764,   765,   767,
     769,   771,   779,   780,   782,   790,   791,   799,   800,   808,
     809,   817,   818,   826,   827,   835,   836,   840,   848,   849,
     851,   853,   855,   857,   859,   867,   869,   873,   881,   882,
     885,   886,   887,   888,   889,   890,   891,   892,   896,   897,
     898,   903,   904,   911,   913,   921,   923,   931,   935,   937,
     941,   949,   951,   955,   959,   967,   968,   972,   973,   981,
     983,   987,   995,   997,   999,  1003,  1005,  1010,  1014,  1015,
    1020,  1024,  1026,  1029,  1030,  1044,  1046,  1053,  1055,  1063,
    1064,  1067,  1070,  1073,  1076,  1079,  1082,  1084,  1088,  1092,
    1096
};
#endif

/** Accessing symbol of state STATE.  */
#define YY_ACCESSING_SYMBOL(State) YY_CAST (yysymbol_kind_t, yystos[State])

#if YYDEBUG || 0
/* The user-facing name of the symbol whose (internal) number is
   YYSYMBOL.  No bounds checking.  */
static const char *yysymbol_name (yysymbol_kind_t yysymbol) YY_ATTRIBUTE_UNUSED;

/* YYTNAME[SYMBOL-NUM] -- String name of the symbol SYMBOL-NUM.
   First, the terminals, then, starting at YYNTOKENS, nonterminals.  */
static const char *const yytname[] =
{
  "\"end of file\"", "error", "\"invalid token\"", "AND_SY", "ASM_SY",
  "ASSIGNMINUS_SY", "ASSIGNMOD_SY", "ASSIGNPLUS_SY", "ASSIGNSLASH_SY",
  "ASSIGNSTAR_SY", "BOOLEAN_SY", "BREAK_SY", "CASE_SY", "CFLOATCONST_SY",
  "COLONCOLON_SY", "CONST_SY", "CONTINUE_SY", "DEFAULT_SY", "DISCARD_SY",
  "DO_SY", "EQ_SY", "ELSE_SY", "ERROR_SY", "EXTERN_SY", "FLOAT_SY",
  "FLOATCONST_SY", "FLOATHCONST_SY", "FLOATXCONST_SY", "FOR_SY", "GE_SY",
  "GG_SY", "GOTO_SY", "IDENT_SY", "IF_SY", "IN_SY", "INLINE_SY",
  "INOUT_SY", "INT_SY", "INTCONST_SY", "INTERNAL_SY", "LE_SY", "LL_SY",
  "MINUSMINUS_SY", "NE_SY", "OR_SY", "OUT_SY", "PACKED_SY", "PLUSPLUS_SY",
  "REGISTER_SY", "RETURN_SY", "ROW_MAJOR_SY", "COLUMN_MAJOR_SY",
  "STATIC_SY", "STRCONST_SY", "STRUCT_SY", "SWITCH_SY", "TEXOBJ_SY",
  "INTERFACE_SY", "THIS_SY", "TYPEDEF_SY", "TYPEIDENT_SY", "UNIFORM_SY",
  "UNSIGNED_SY", "VARYING_SY", "VOID_SY", "WHILE_SY",
  "FIRST_USER_TOKEN_SY", "';'", "','", "'='", "'}'", "':'", "'<'", "'>'",
  "'('", "')'", "'['", "']'", "'{'", "'.'", "'+'", "'-'", "'!'", "'~'",
  "'*'", "'/'", "'%'", "'&'", "'^'", "'|'", "'?'", "$accept",
  "compilation_unit", "external_declaration", "declaration",
  "abstract_declaration", "declaration_specifiers",
  "abstract_declaration_specifiers", "abstract_declaration_specifiers2",
  "init_declarator_list", "init_declarator", "type_specifier",
  "type_qualifier", "type_domain", "storage_class", "function_specifier",
  "in_out", "struct_or_connector_specifier", "struct_compound_header",
  "struct_or_connector_header", "struct_identifier",
  "untagged_struct_header", "struct_declaration_list",
  "struct_declaration", "annotation", "$@1", "annotation_decl_list",
  "annotation_string", "declarator", "semantic_declarator",
  "basic_declarator", "array_size", "function_decl_header",
  "abstract_declarator", "parameter_list", "parameter_declaration",
  "abstract_parameter_list", "non_empty_abstract_parameter_list",
  "initializer", "initializer_list", "variable", "basic_variable",
  "primary_expression", "postfix_expression", "actual_argument_list",
  "non_empty_argument_list", "comma_expression", "expression_list",
  "unary_expression", "cast_expression", "multiplicative_expression",
  "additive_expression", "shift_expression", "relational_expression",
  "equality_expression", "AND_expression", "exclusive_OR_expression",
  "inclusive_OR_expression", "logical_AND_expression",
  "logical_OR_expression", "conditional_expression", "conditional_test",
  "expression", "function_definition", "function_definition_header",
  "statement", "balanced_statement", "dangling_statement",
  "statement_attribute", "discard_statement", "jump_statement",
  "if_statement", "dangling_if", "if_header", "compound_statement",
  "compound_header", "compound_tail", "block_item_list", "block_item",
  "expression_statement", "expression_statement2", "iteration_statement",
  "dangling_iteration", "for_header", "for_init_opt",
  "boolean_scalar_expression", "for_expression_opt", "for_expression",
  "boolean_expression_opt", "return_statement", "member_identifier",
  "scope_identifier", "semantics_identifier", "type_identifier",
  "variable_identifier", "identifier", "constant", YY_NULLPTR
};

static const char *
yysymbol_name (yysymbol_kind_t yysymbol)
{
  return yytname[yysymbol];
}
#endif

#define YYPACT_NINF (-274)

#define yypact_value_is_default(Yyn) \
  ((Yyn) == YYPACT_NINF)

#define YYTABLE_NINF (-234)

#define yytable_value_is_error(Yyn) \
  0

/* YYPACT[STATE-NUM] -- Index in YYTABLE of the portion describing
   STATE-NUM.  */
static const yytype_int16 yypact[] =
{
    1669,  -274,  -274,  -274,   -30,  -274,  -274,  -274,  -274,  -274,
    -274,  -274,  -274,  1803,  -274,  -274,  -274,    -8,  -274,    -8,
    1803,  -274,  -274,    33,  -274,  -274,  1621,  -274,  -274,    29,
    -274,   774,  -274,  1803,  1803,  1803,  1803,  1803,  -274,    -5,
      -5,  -274,   362,  -274,  -274,  -274,  -274,     9,  -274,  -274,
    -274,  -274,  -274,  -274,  -274,  -274,    88,  -274,   -14,  -274,
       0,    65,   120,  1444,   129,  -274,  -274,  -274,  -274,  -274,
    -274,  -274,  -274,  -274,  -274,  -274,  -274,  -274,  1717,  -274,
    1717,    79,  -274,   100,   842,   720,  -274,  -274,  -274,   123,
     124,  -274,  1322,  1322,   902,   126,  -274,  -274,   646,   155,
    1322,  1322,  1322,  1322,  -274,    29,    50,  -274,  -274,  -274,
      92,  -274,  -274,   -65,    10,    34,    -6,    75,   119,   130,
     118,   205,   -28,  -274,   121,  -274,  -274,  -274,  -274,   720,
    -274,  -274,  -274,  -274,   720,  -274,   448,   522,  -274,  -274,
    -274,  -274,  -274,   584,    95,  -274,   198,  -274,   206,  -274,
      -8,  -274,    12,   962,  -274,  -274,  -274,   -15,  -274,  1022,
    -274,    12,    14,    40,  -274,   144,   153,   193,  -274,  1535,
    -274,  -274,  1578,  -274,  -274,  -274,    50,   159,   172,  -274,
    1382,  1382,     8,  -274,  -274,  -274,   171,  1382,   164,  -274,
      41,    89,    48,  -274,  -274,  -274,  -274,   173,  1382,   -12,
    1382,  1382,  1382,  1382,  1382,  -274,  -274,  1382,  1082,  1382,
      16,  1382,  1382,  1382,  1382,  1382,  1382,  1382,  1382,  1382,
    1382,  1382,  1382,  1382,  1382,  1382,  1382,  1382,  1382,  1382,
    -274,  -274,  -274,   219,  -274,  -274,   448,  -274,  -274,    12,
     176,  -274,   177,  -274,  1382,   193,  -274,  -274,  -274,  -274,
     962,  -274,  -274,  -274,   174,  -274,  -274,   170,  -274,   180,
     175,  1760,  -274,  -274,  1803,  -274,  -274,  -274,  -274,  -274,
     178,  -274,   179,  -274,   181,  1382,  1382,  -274,  1382,  -274,
     212,  -274,    97,  -274,   182,   183,  -274,  -274,  -274,  -274,
    -274,  -274,   185,   190,  -274,   186,  -274,  -274,  -274,  -274,
    -274,  -274,   -65,   -65,    10,    10,    34,    34,    34,    34,
      -6,    -6,    75,   119,   130,   118,   205,   191,   720,  -274,
     197,  1142,  -274,  -274,  -274,  -274,    77,  1492,   193,  -274,
     962,  1202,  -274,  -274,  1382,  -274,   720,  -274,  -274,  -274,
     192,  1382,  -274,   194,   962,  -274,  1382,  -274,  1382,  -274,
    -274,  -274,   203,   780,  -274,  -274,  -274,   193,   196,  -274,
    -274,   199,   200,  -274,  -274,   201,  -274,   962,   107,  -274,
    -274,  1262,  -274,  -274,   184,  -274,  -274,   207,  -274,   113,
     962,  -274,   202,   220,   213,  -274,  -274,   720,  -274,  -274,
    -274,  -274
};

/* YYDEFACT[STATE-NUM] -- Default reduction number in state STATE-NUM.
   Performed when YYTABLE does not specify something else to do.  Zero
   means the default is an error.  */
static const yytype_uint8 yydefact[] =
{
       0,    40,    36,    41,     0,    46,    34,    49,    47,    51,
      31,    48,    50,     0,    42,    43,    45,    62,    37,     0,
       0,   233,    44,     0,    35,     6,     0,     2,     4,     0,
      11,    13,    20,     0,     0,     0,     0,     0,    38,    54,
       0,     5,     0,    39,     9,    19,   235,    56,    61,    60,
      59,    12,    32,    33,     1,     3,    80,     7,     0,    27,
      29,    74,    76,     0,     0,    79,    26,    21,    23,    22,
      25,    24,    14,    16,    15,    18,    17,   203,     0,    55,
       0,     0,   237,     0,     0,     0,   238,   239,   240,     0,
       0,   236,     0,     0,     0,     0,   210,   176,     0,     0,
       0,     0,     0,     0,   207,     0,    20,   107,   104,   114,
     128,   135,   137,   141,   144,   147,   152,   155,   157,   159,
     161,   163,   165,   168,     0,   211,   208,   178,   179,     0,
     181,   182,   185,   188,     0,   180,     0,     0,   205,   183,
     223,   184,   189,     0,     0,   186,     0,   106,   234,   108,
       0,     8,     0,     0,   177,    67,    75,     0,    87,     0,
      97,     0,    88,     0,    91,     0,    96,     0,    65,     0,
      63,    66,     0,   195,   196,   193,     0,     0,     0,   217,
       0,     0,   128,   130,   129,   228,     0,     0,     0,    88,
       0,     0,     0,   131,   132,   133,   134,    29,     0,     0,
       0,     0,     0,     0,     0,   116,   115,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
     187,   190,   198,   178,   204,   202,     0,   175,   206,     0,
       0,   218,   221,   209,     0,     0,    57,    58,   232,    28,
       0,    30,    99,    69,     0,    77,    83,     0,    86,    93,
      10,     0,    84,    85,     0,    81,    52,    64,    53,   194,
       0,   220,     0,   227,     0,     0,     0,   110,     0,   109,
       0,   191,     0,   126,     0,     0,   170,   171,   172,   173,
     174,   169,     0,   121,   122,     0,   230,   117,   229,   138,
     139,   140,   142,   143,   146,   145,   151,   150,   148,   149,
     153,   154,   156,   158,   160,   162,   164,     0,     0,   201,
     219,     0,   224,   105,   234,   102,     0,     0,     0,    82,
       0,     0,    92,    98,     0,   200,     0,   136,   125,   124,
       0,     0,   111,     0,     0,   119,     0,   118,     0,   197,
     199,   225,     0,     0,   100,    68,    70,     0,     0,    94,
      90,     0,     0,   212,   215,     0,   127,     0,     0,   123,
     166,     0,   101,   103,    72,    78,    89,     0,   192,     0,
       0,   112,     0,     0,     0,   213,   113,     0,    73,    71,
     214,   216
};

/* YYPGOTO[NTERM-NUM].  */
static const yytype_int16 yypgoto[] =
{
    -274,  -274,   253,     1,   -88,   -31,    23,  -274,    43,   132,
       5,   252,   255,   257,   258,   260,  -274,   254,  -274,   274,
    -274,   218,   -62,  -274,  -274,  -274,  -274,   -25,  -274,  -274,
     -32,  -274,  -274,  -274,    39,  -274,  -274,  -144,  -273,  -274,
      56,  -274,   131,  -274,  -274,  -274,  -274,    27,  -183,   -36,
     -33,    -4,   -19,    78,    80,    81,    76,    84,  -274,  -146,
    -274,   -49,    51,  -274,   -71,  -126,  -123,  -274,  -274,  -274,
    -274,  -274,  -274,  -274,   150,    70,   187,  -122,  -274,    64,
    -274,  -274,  -274,  -274,  -165,   -58,  -136,  -274,  -274,  -274,
    -274,   152,    94,  -274,   -17,  -274
};

/* YYDEFGOTO[NTERM-NUM].  */
static const yytype_int16 yydefgoto[] =
{
       0,    26,    27,   104,   160,    29,    30,    31,    58,    59,
     176,    33,    34,    35,    36,    37,    38,    78,    39,    47,
      40,   169,   170,   156,   253,   327,   384,   197,    61,    62,
     257,    63,   260,   163,   164,   165,   166,   325,   326,   107,
     108,   109,   110,   292,   293,   190,   282,   111,   112,   113,
     114,   115,   116,   117,   118,   119,   120,   121,   122,   123,
     124,   125,   171,    42,   126,   127,   128,   129,   130,   131,
     132,   133,   134,   135,   136,   235,   137,   138,   139,   140,
     141,   142,   143,   240,   272,   241,   144,   352,   145,   297,
     146,   246,    43,   147,   148,   149
};

/* YYTABLE[YYPACT[STATE-NUM]] -- What to do in state STATE-NUM.  If
   positive, shift that token.  If negative, reduce the rule whose
   number is the opposite.  If YYTABLE_NINF, syntax error.  */
static const yytype_int16 yytable[] =
{
      49,    28,    49,   230,    60,    32,   231,   242,   233,   251,
     188,   105,    65,   258,   178,   238,   228,    46,    32,   211,
     212,   213,   274,   218,    46,    32,   284,    28,   299,   300,
     301,    32,   161,   254,   219,   177,    45,    44,    32,    32,
      32,    32,    32,    51,    46,   186,   -11,   106,    46,   191,
     205,    41,    21,   151,   152,   206,    72,    73,    74,    75,
      76,    46,  -167,   232,   216,   285,   220,   221,    32,   153,
      52,   368,    56,    77,   -11,   217,   296,    41,   154,   168,
     150,   168,   208,    32,   209,    32,   162,   210,    65,    56,
     214,   215,   337,    21,   379,   222,    57,   200,   201,   202,
     203,   204,  -233,   106,   252,   105,   105,   267,   261,   276,
     267,    48,   239,    48,   238,   262,   277,    53,   223,   183,
     184,   189,   280,    64,   198,   281,   199,   193,   194,   195,
     196,   271,   191,   248,   205,    65,   259,   155,   271,   206,
     248,   106,   106,   167,    65,   353,   173,   354,   106,   283,
     265,   286,   287,   288,   289,   290,   351,   278,   291,   294,
     295,   207,   243,   244,   279,   341,   208,   174,   209,   362,
     168,   210,   342,   168,    32,   380,   333,    32,   302,   303,
     317,   380,   381,   304,   305,   258,   359,   192,   386,    79,
      79,   157,   349,   298,   158,   350,   159,   179,   180,    64,
     187,   252,   370,   310,   311,   105,   224,   226,   227,   373,
     363,   229,   245,   364,   306,   307,   308,   309,   225,   263,
    -231,   264,    65,   182,   182,    46,   269,   338,   324,   339,
     161,   182,   182,   182,   182,   242,   373,   270,   273,   275,
     318,   106,   153,   321,   247,   244,    64,   329,   328,   330,
     340,   331,   334,   383,   335,    64,   336,   344,   346,   343,
     345,   390,   348,   347,   391,   152,    32,   365,   367,    32,
     371,   375,   271,   388,   385,   377,   376,   387,   378,    55,
     389,   252,   320,    67,   249,   271,    68,   189,    69,    70,
     182,    71,   366,    50,    80,   252,   105,   369,   172,   361,
     332,   323,   312,   315,   252,   313,   319,   314,   322,   255,
     357,   358,   316,   382,     0,     0,     0,     0,   252,     0,
       0,     0,     0,   236,     0,     0,     0,     0,   356,     0,
       0,   252,    32,    64,     0,     0,     0,     0,     0,     0,
     374,     0,   182,   182,   182,   182,   182,   182,   182,   182,
     182,   182,   182,   182,   182,   182,   182,   182,   182,   182,
       0,     0,     0,     1,     0,     0,     0,     0,     0,     0,
       0,     0,     2,    81,     0,    82,     0,     3,    83,     0,
      84,    85,     0,     0,     4,     5,     6,    86,    87,    88,
      89,     0,     0,     0,    46,    90,     7,     8,     9,    10,
      91,    11,     0,     0,    92,     0,   182,    12,    13,    93,
       0,    94,    14,    15,    16,     0,    17,     0,    18,    19,
       0,    20,    21,    22,    23,     0,    24,    95,     0,    96,
       0,     0,    97,     0,     0,     0,    98,     0,    99,     0,
      77,     0,   100,   101,   102,   103,     0,     0,     0,     1,
       0,     0,     0,     0,     0,     0,     0,     0,     2,    81,
       0,    82,   182,     3,    83,     0,    84,    85,     0,     0,
       4,     5,     6,    86,    87,    88,    89,     0,     0,   182,
      46,    90,     7,     8,     9,    10,    91,    11,     0,     0,
      92,     0,     0,    12,    13,    93,     0,    94,    14,    15,
      16,     0,    17,     0,    18,    19,     0,    20,    21,    22,
      23,     0,    24,    95,     0,    96,     0,     0,   234,     0,
       0,     0,    98,     1,    99,     0,    77,     0,   100,   101,
     102,   103,     2,    81,     0,    82,     0,     3,    83,     0,
      84,    85,     0,     0,     4,     5,     6,    86,    87,    88,
      89,     0,     0,     0,    46,    90,     7,     8,     9,    10,
      91,    11,     0,     0,    92,     0,     0,    12,    13,    93,
       0,    94,    14,    15,    16,     0,    17,     0,    18,    19,
       0,    20,    21,    22,    23,     1,    24,    95,     0,    96,
       0,     0,   237,     0,     2,     0,    98,    82,    99,     3,
      77,     0,   100,   101,   102,   103,     0,     5,     6,    86,
      87,    88,     0,     0,     0,     0,    46,     0,     7,     8,
       9,    10,    91,    11,     0,     0,    92,     0,     0,    12,
      13,    93,     0,     0,    14,    15,    16,     0,    17,     0,
      18,    19,     0,    20,    21,    22,    23,     1,    24,     0,
       0,  -222,     0,     0,     0,     0,     2,     0,    98,    82,
       0,     3,     0,     0,   100,   101,   102,   103,     0,     5,
       6,    86,    87,    88,     0,     0,     0,     0,    46,     0,
       7,     8,     9,    10,    91,    11,     0,     0,    92,     0,
       0,    12,    13,    93,     0,     0,    14,    15,    16,     0,
      17,     0,    18,    19,     0,     0,    21,    22,    23,     0,
      24,     0,     0,     0,     0,     0,     0,     0,     0,     0,
      98,     1,     0,     0,     0,     0,   100,   101,   102,   103,
       2,    81,     0,    82,     0,     0,    83,     0,    84,    85,
       0,     0,     0,     0,     6,    86,    87,    88,    89,     0,
       0,     0,    46,    90,     0,     0,     0,    10,    91,     0,
       0,     0,    92,     0,     0,     0,     0,    93,     0,    94,
       0,     0,     0,     0,    17,     0,    18,    19,     0,     0,
      21,     1,    23,     0,    24,    95,     0,    96,     0,     3,
       2,     0,     0,    82,    98,     0,    99,     5,    77,     0,
     100,   101,   102,   103,     6,    86,    87,    88,     7,     8,
       9,     0,    46,    11,     0,     0,     0,    10,    91,    12,
      66,     0,    92,     0,    14,    15,    16,    93,     0,     0,
       0,     0,     0,     0,    17,    22,    18,    19,     0,     0,
      21,     0,    23,     1,    24,     0,     0,     0,     0,     0,
     372,     0,     2,     0,    98,    82,     0,     0,   250,     0,
     100,   101,   102,   103,     0,     0,     6,    86,    87,    88,
       0,     0,     0,     0,    46,     0,     0,     0,     0,    10,
      91,     0,     0,     0,    92,     0,     0,     0,     0,    93,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     1,    23,     0,    24,     0,     0,   175,
       0,     0,     2,     0,     0,    82,    98,     0,     0,     0,
       0,     0,   100,   101,   102,   103,     6,    86,    87,    88,
       0,     0,     0,     0,    46,     0,     0,     0,     0,    10,
      91,     0,     0,     0,    92,     0,     0,     0,     0,    93,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     1,    23,     0,    24,     0,     0,   185,
       0,     0,     2,     0,     0,    82,    98,     0,     0,     0,
       0,     0,   100,   101,   102,   103,     6,    86,    87,    88,
       0,     0,     0,     0,    46,     0,     0,     0,     0,    10,
      91,     0,     0,     0,    92,     0,     0,     0,     0,    93,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     1,    23,     0,    24,     0,     0,     0,
       0,     0,     2,     0,     0,    82,    98,     0,     0,     0,
     250,     0,   100,   101,   102,   103,     6,    86,    87,    88,
       0,     0,     0,     0,    46,     0,     0,     0,     0,    10,
      91,     0,     0,     0,    92,     0,     0,     0,     0,    93,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     1,    23,     0,    24,     0,     0,     0,
       0,     0,     2,     0,     0,    82,    98,     0,     0,   256,
       0,     0,   100,   101,   102,   103,     6,    86,    87,    88,
       0,     0,     0,     0,    46,     0,     0,     0,     0,    10,
      91,     0,     0,     0,    92,     0,     0,     0,     0,    93,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     1,    23,     0,    24,     0,     0,     0,
       0,     0,     2,     0,     0,    82,    98,  -120,     0,     0,
       0,     0,   100,   101,   102,   103,     6,    86,    87,    88,
       0,     0,     0,     0,    46,     0,     0,     0,     0,    10,
      91,     0,     0,     0,    92,     0,     0,     0,     0,    93,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     1,    23,     0,    24,     0,     0,  -226,
       0,     0,     2,     0,     0,    82,    98,     0,     0,     0,
       0,     0,   100,   101,   102,   103,     6,    86,    87,    88,
       0,     0,     0,     0,    46,     0,     0,     0,     0,    10,
      91,     0,     0,     0,    92,     0,     0,     0,     0,    93,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     1,    23,     0,    24,     0,     0,     0,
       0,     0,     2,     0,     0,    82,    98,     0,     0,   360,
       0,     0,   100,   101,   102,   103,     6,    86,    87,    88,
       0,     0,     0,     0,    46,     0,     0,     0,     0,    10,
      91,     0,     0,     0,    92,     0,     0,     0,     0,    93,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     1,    23,     0,    24,     0,     0,     0,
       0,     0,     2,     0,     0,    82,    98,  -222,     0,     0,
       0,     0,   100,   101,   102,   103,     6,    86,    87,    88,
       0,     0,     0,     0,    46,     0,     0,     0,     0,    10,
      91,     0,     0,     0,    92,     0,     0,     0,     0,    93,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     1,    23,     0,    24,     0,     0,     0,
       0,     0,     2,     0,     0,    82,   181,     0,     0,     0,
       0,     0,   100,   101,   102,   103,     6,    86,    87,    88,
       0,     0,     0,     0,    46,     0,     0,     0,     0,    10,
      91,     0,     0,     0,    92,     0,     0,     0,     0,    93,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     0,    23,     1,    24,     0,     0,     0,
       0,     0,     0,     0,     2,     0,    98,     0,     0,     3,
       0,     0,   100,   101,   102,   103,     0,     5,     6,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     7,     8,
       9,    10,     0,    11,     0,     0,     0,     0,     0,    12,
      13,     0,     0,     1,    14,    15,    16,     0,    17,     0,
      18,    19,     2,    20,    21,    22,    23,     3,    24,     0,
       0,     0,     0,     0,     4,     5,     6,     0,     0,   -95,
       0,     0,     0,     0,    46,     0,     7,     8,     9,    10,
       0,    11,     0,     0,     0,     0,     1,    12,    13,     0,
       0,     0,    14,    15,    16,     2,    17,     0,    18,    19,
       3,    20,    21,    22,    23,     0,    24,     4,     5,     6,
       0,     0,     0,     0,     0,   355,     0,     0,     0,     7,
       8,     9,    10,     0,    11,     0,     0,     0,     0,     1,
      12,    13,     0,     0,     0,    14,    15,    16,     2,    17,
       0,    18,    19,     3,    20,    21,    22,    23,     0,    24,
       4,     5,     6,     0,     0,   266,     0,     0,     0,     0,
       0,     0,     7,     8,     9,    10,     0,    11,     0,     0,
       0,    54,     1,    12,    13,     0,     0,     0,    14,    15,
      16,     2,    17,     0,    18,    19,     3,    20,    21,    22,
      23,     0,    24,     4,     5,     6,     0,     0,   268,     0,
       0,     0,     0,     0,     0,     7,     8,     9,    10,     0,
      11,     0,     0,     0,     0,     0,    12,    13,     0,     0,
       1,    14,    15,    16,     0,    17,     0,    18,    19,     2,
      20,    21,    22,    23,     3,    24,     0,     0,    25,     0,
       0,     4,     5,     6,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     7,     8,     9,    10,     0,    11,     0,
       0,     0,     0,     0,    12,    13,     0,     0,     1,    14,
      15,    16,     0,    17,     0,    18,    19,     2,    20,    21,
      22,    23,     3,    24,     0,     0,    25,     0,     0,     4,
       5,     6,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     7,     8,     9,    10,     0,    11,     0,     0,     0,
       0,     1,    12,    13,     0,     0,     0,    14,    15,    16,
       2,    17,     0,    18,    19,     3,    20,    21,    22,    23,
       0,    24,     0,     5,     6,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     7,     8,     9,    10,     0,    11,
       0,     0,     0,     0,     1,    12,    13,     0,     0,     0,
      14,    15,    16,     2,    17,     0,    18,    19,     3,    20,
      21,    22,    23,     0,    24,     0,     5,     6,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     7,     8,     9,
      10,     0,    11,     0,     0,     0,     0,     0,    12,    13,
       0,     0,     0,    14,    15,    16,     0,    17,     0,    18,
      19,     0,     0,    21,    22,    23,     0,    24
};

static const yytype_int16 yycheck[] =
{
      17,     0,    19,   129,    29,     0,   129,   143,   134,   153,
      98,    42,    29,   159,    85,   137,    44,    32,    13,    84,
      85,    86,   187,    29,    32,    20,    38,    26,   211,   212,
     213,    26,    63,    48,    40,    84,    13,    67,    33,    34,
      35,    36,    37,    20,    32,    94,    32,    42,    32,    98,
      42,     0,    60,    67,    68,    47,    33,    34,    35,    36,
      37,    32,    90,   134,    30,    77,    72,    73,    63,    69,
      37,   344,    60,    78,    60,    41,    60,    26,    78,    78,
      71,    80,    74,    78,    76,    80,    63,    79,   105,    60,
      80,    81,   275,    60,   367,    20,    67,     5,     6,     7,
       8,     9,    14,    98,   153,   136,   137,   169,    68,    68,
     172,    17,   143,    19,   236,    75,    75,    23,    43,    92,
      93,    98,    74,    29,    74,    77,    76,   100,   101,   102,
     103,   180,   181,   150,    42,   152,   161,    72,   187,    47,
     157,   136,   137,    14,   161,    68,    67,    70,   143,   198,
     167,   200,   201,   202,   203,   204,   321,    68,   207,   208,
     209,    69,    67,    68,    75,    68,    74,    67,    76,   334,
     169,    79,    75,   172,   169,    68,   264,   172,   214,   215,
     229,    68,    75,   216,   217,   331,   330,    32,    75,    39,
      40,    71,   318,   210,    74,   318,    76,    74,    74,   105,
      74,   250,   348,   222,   223,   236,    87,    89,     3,   353,
     336,    90,    14,   336,   218,   219,   220,   221,    88,    75,
      14,    68,   239,    92,    93,    32,    67,   276,   245,   278,
     261,   100,   101,   102,   103,   371,   380,    65,    67,    75,
      21,   236,    69,    67,   150,    68,   152,    77,    74,    69,
      38,    76,    74,    69,    75,   161,    75,    74,    68,    77,
      75,   387,    71,    77,   387,    68,   261,    75,    74,   264,
      67,    75,   321,    53,    67,    75,    77,    75,    77,    26,
      67,   330,   239,    31,   152,   334,    31,   264,    31,    31,
     159,    31,   341,    19,    40,   344,   327,   346,    80,   331,
     261,   245,   224,   227,   353,   225,   236,   226,   244,   157,
     327,   328,   228,   371,    -1,    -1,    -1,    -1,   367,    -1,
      -1,    -1,    -1,   136,    -1,    -1,    -1,    -1,   327,    -1,
      -1,   380,   327,   239,    -1,    -1,    -1,    -1,    -1,    -1,
     357,    -1,   211,   212,   213,   214,   215,   216,   217,   218,
     219,   220,   221,   222,   223,   224,   225,   226,   227,   228,
      -1,    -1,    -1,     1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    10,    11,    -1,    13,    -1,    15,    16,    -1,
      18,    19,    -1,    -1,    22,    23,    24,    25,    26,    27,
      28,    -1,    -1,    -1,    32,    33,    34,    35,    36,    37,
      38,    39,    -1,    -1,    42,    -1,   275,    45,    46,    47,
      -1,    49,    50,    51,    52,    -1,    54,    -1,    56,    57,
      -1,    59,    60,    61,    62,    -1,    64,    65,    -1,    67,
      -1,    -1,    70,    -1,    -1,    -1,    74,    -1,    76,    -1,
      78,    -1,    80,    81,    82,    83,    -1,    -1,    -1,     1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    10,    11,
      -1,    13,   331,    15,    16,    -1,    18,    19,    -1,    -1,
      22,    23,    24,    25,    26,    27,    28,    -1,    -1,   348,
      32,    33,    34,    35,    36,    37,    38,    39,    -1,    -1,
      42,    -1,    -1,    45,    46,    47,    -1,    49,    50,    51,
      52,    -1,    54,    -1,    56,    57,    -1,    59,    60,    61,
      62,    -1,    64,    65,    -1,    67,    -1,    -1,    70,    -1,
      -1,    -1,    74,     1,    76,    -1,    78,    -1,    80,    81,
      82,    83,    10,    11,    -1,    13,    -1,    15,    16,    -1,
      18,    19,    -1,    -1,    22,    23,    24,    25,    26,    27,
      28,    -1,    -1,    -1,    32,    33,    34,    35,    36,    37,
      38,    39,    -1,    -1,    42,    -1,    -1,    45,    46,    47,
      -1,    49,    50,    51,    52,    -1,    54,    -1,    56,    57,
      -1,    59,    60,    61,    62,     1,    64,    65,    -1,    67,
      -1,    -1,    70,    -1,    10,    -1,    74,    13,    76,    15,
      78,    -1,    80,    81,    82,    83,    -1,    23,    24,    25,
      26,    27,    -1,    -1,    -1,    -1,    32,    -1,    34,    35,
      36,    37,    38,    39,    -1,    -1,    42,    -1,    -1,    45,
      46,    47,    -1,    -1,    50,    51,    52,    -1,    54,    -1,
      56,    57,    -1,    59,    60,    61,    62,     1,    64,    -1,
      -1,    67,    -1,    -1,    -1,    -1,    10,    -1,    74,    13,
      -1,    15,    -1,    -1,    80,    81,    82,    83,    -1,    23,
      24,    25,    26,    27,    -1,    -1,    -1,    -1,    32,    -1,
      34,    35,    36,    37,    38,    39,    -1,    -1,    42,    -1,
      -1,    45,    46,    47,    -1,    -1,    50,    51,    52,    -1,
      54,    -1,    56,    57,    -1,    -1,    60,    61,    62,    -1,
      64,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      74,     1,    -1,    -1,    -1,    -1,    80,    81,    82,    83,
      10,    11,    -1,    13,    -1,    -1,    16,    -1,    18,    19,
      -1,    -1,    -1,    -1,    24,    25,    26,    27,    28,    -1,
      -1,    -1,    32,    33,    -1,    -1,    -1,    37,    38,    -1,
      -1,    -1,    42,    -1,    -1,    -1,    -1,    47,    -1,    49,
      -1,    -1,    -1,    -1,    54,    -1,    56,    57,    -1,    -1,
      60,     1,    62,    -1,    64,    65,    -1,    67,    -1,    15,
      10,    -1,    -1,    13,    74,    -1,    76,    23,    78,    -1,
      80,    81,    82,    83,    24,    25,    26,    27,    34,    35,
      36,    -1,    32,    39,    -1,    -1,    -1,    37,    38,    45,
      46,    -1,    42,    -1,    50,    51,    52,    47,    -1,    -1,
      -1,    -1,    -1,    -1,    54,    61,    56,    57,    -1,    -1,
      60,    -1,    62,     1,    64,    -1,    -1,    -1,    -1,    -1,
      70,    -1,    10,    -1,    74,    13,    -1,    -1,    78,    -1,
      80,    81,    82,    83,    -1,    -1,    24,    25,    26,    27,
      -1,    -1,    -1,    -1,    32,    -1,    -1,    -1,    -1,    37,
      38,    -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,    47,
      -1,    -1,    -1,    -1,    -1,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,     1,    62,    -1,    64,    -1,    -1,    67,
      -1,    -1,    10,    -1,    -1,    13,    74,    -1,    -1,    -1,
      -1,    -1,    80,    81,    82,    83,    24,    25,    26,    27,
      -1,    -1,    -1,    -1,    32,    -1,    -1,    -1,    -1,    37,
      38,    -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,    47,
      -1,    -1,    -1,    -1,    -1,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,     1,    62,    -1,    64,    -1,    -1,    67,
      -1,    -1,    10,    -1,    -1,    13,    74,    -1,    -1,    -1,
      -1,    -1,    80,    81,    82,    83,    24,    25,    26,    27,
      -1,    -1,    -1,    -1,    32,    -1,    -1,    -1,    -1,    37,
      38,    -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,    47,
      -1,    -1,    -1,    -1,    -1,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,     1,    62,    -1,    64,    -1,    -1,    -1,
      -1,    -1,    10,    -1,    -1,    13,    74,    -1,    -1,    -1,
      78,    -1,    80,    81,    82,    83,    24,    25,    26,    27,
      -1,    -1,    -1,    -1,    32,    -1,    -1,    -1,    -1,    37,
      38,    -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,    47,
      -1,    -1,    -1,    -1,    -1,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,     1,    62,    -1,    64,    -1,    -1,    -1,
      -1,    -1,    10,    -1,    -1,    13,    74,    -1,    -1,    77,
      -1,    -1,    80,    81,    82,    83,    24,    25,    26,    27,
      -1,    -1,    -1,    -1,    32,    -1,    -1,    -1,    -1,    37,
      38,    -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,    47,
      -1,    -1,    -1,    -1,    -1,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,     1,    62,    -1,    64,    -1,    -1,    -1,
      -1,    -1,    10,    -1,    -1,    13,    74,    75,    -1,    -1,
      -1,    -1,    80,    81,    82,    83,    24,    25,    26,    27,
      -1,    -1,    -1,    -1,    32,    -1,    -1,    -1,    -1,    37,
      38,    -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,    47,
      -1,    -1,    -1,    -1,    -1,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,     1,    62,    -1,    64,    -1,    -1,    67,
      -1,    -1,    10,    -1,    -1,    13,    74,    -1,    -1,    -1,
      -1,    -1,    80,    81,    82,    83,    24,    25,    26,    27,
      -1,    -1,    -1,    -1,    32,    -1,    -1,    -1,    -1,    37,
      38,    -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,    47,
      -1,    -1,    -1,    -1,    -1,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,     1,    62,    -1,    64,    -1,    -1,    -1,
      -1,    -1,    10,    -1,    -1,    13,    74,    -1,    -1,    77,
      -1,    -1,    80,    81,    82,    83,    24,    25,    26,    27,
      -1,    -1,    -1,    -1,    32,    -1,    -1,    -1,    -1,    37,
      38,    -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,    47,
      -1,    -1,    -1,    -1,    -1,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,     1,    62,    -1,    64,    -1,    -1,    -1,
      -1,    -1,    10,    -1,    -1,    13,    74,    75,    -1,    -1,
      -1,    -1,    80,    81,    82,    83,    24,    25,    26,    27,
      -1,    -1,    -1,    -1,    32,    -1,    -1,    -1,    -1,    37,
      38,    -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,    47,
      -1,    -1,    -1,    -1,    -1,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,     1,    62,    -1,    64,    -1,    -1,    -1,
      -1,    -1,    10,    -1,    -1,    13,    74,    -1,    -1,    -1,
      -1,    -1,    80,    81,    82,    83,    24,    25,    26,    27,
      -1,    -1,    -1,    -1,    32,    -1,    -1,    -1,    -1,    37,
      38,    -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,    47,
      -1,    -1,    -1,    -1,    -1,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,    -1,    62,     1,    64,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    10,    -1,    74,    -1,    -1,    15,
      -1,    -1,    80,    81,    82,    83,    -1,    23,    24,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    34,    35,
      36,    37,    -1,    39,    -1,    -1,    -1,    -1,    -1,    45,
      46,    -1,    -1,     1,    50,    51,    52,    -1,    54,    -1,
      56,    57,    10,    59,    60,    61,    62,    15,    64,    -1,
      -1,    -1,    -1,    -1,    22,    23,    24,    -1,    -1,    75,
      -1,    -1,    -1,    -1,    32,    -1,    34,    35,    36,    37,
      -1,    39,    -1,    -1,    -1,    -1,     1,    45,    46,    -1,
      -1,    -1,    50,    51,    52,    10,    54,    -1,    56,    57,
      15,    59,    60,    61,    62,    -1,    64,    22,    23,    24,
      -1,    -1,    -1,    -1,    -1,    73,    -1,    -1,    -1,    34,
      35,    36,    37,    -1,    39,    -1,    -1,    -1,    -1,     1,
      45,    46,    -1,    -1,    -1,    50,    51,    52,    10,    54,
      -1,    56,    57,    15,    59,    60,    61,    62,    -1,    64,
      22,    23,    24,    -1,    -1,    70,    -1,    -1,    -1,    -1,
      -1,    -1,    34,    35,    36,    37,    -1,    39,    -1,    -1,
      -1,     0,     1,    45,    46,    -1,    -1,    -1,    50,    51,
      52,    10,    54,    -1,    56,    57,    15,    59,    60,    61,
      62,    -1,    64,    22,    23,    24,    -1,    -1,    70,    -1,
      -1,    -1,    -1,    -1,    -1,    34,    35,    36,    37,    -1,
      39,    -1,    -1,    -1,    -1,    -1,    45,    46,    -1,    -1,
       1,    50,    51,    52,    -1,    54,    -1,    56,    57,    10,
      59,    60,    61,    62,    15,    64,    -1,    -1,    67,    -1,
      -1,    22,    23,    24,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    34,    35,    36,    37,    -1,    39,    -1,
      -1,    -1,    -1,    -1,    45,    46,    -1,    -1,     1,    50,
      51,    52,    -1,    54,    -1,    56,    57,    10,    59,    60,
      61,    62,    15,    64,    -1,    -1,    67,    -1,    -1,    22,
      23,    24,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    34,    35,    36,    37,    -1,    39,    -1,    -1,    -1,
      -1,     1,    45,    46,    -1,    -1,    -1,    50,    51,    52,
      10,    54,    -1,    56,    57,    15,    59,    60,    61,    62,
      -1,    64,    -1,    23,    24,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    34,    35,    36,    37,    -1,    39,
      -1,    -1,    -1,    -1,     1,    45,    46,    -1,    -1,    -1,
      50,    51,    52,    10,    54,    -1,    56,    57,    15,    59,
      60,    61,    62,    -1,    64,    -1,    23,    24,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    34,    35,    36,
      37,    -1,    39,    -1,    -1,    -1,    -1,    -1,    45,    46,
      -1,    -1,    -1,    50,    51,    52,    -1,    54,    -1,    56,
      57,    -1,    -1,    60,    61,    62,    -1,    64
};

/* YYSTOS[STATE-NUM] -- The symbol kind of the accessing symbol of
   state STATE-NUM.  */
static const yytype_uint8 yystos[] =
{
       0,     1,    10,    15,    22,    23,    24,    34,    35,    36,
      37,    39,    45,    46,    50,    51,    52,    54,    56,    57,
      59,    60,    61,    62,    64,    67,    92,    93,    94,    96,
      97,    98,   101,   102,   103,   104,   105,   106,   107,   109,
     111,   153,   154,   183,    67,    97,    32,   110,   183,   185,
     110,    97,    37,   183,     0,    93,    60,    67,    99,   100,
     118,   119,   120,   122,   183,   185,    46,   102,   103,   104,
     105,   106,    97,    97,    97,    97,    97,    78,   108,   165,
     108,    11,    13,    16,    18,    19,    25,    26,    27,    28,
      33,    38,    42,    47,    49,    65,    67,    70,    74,    76,
      80,    81,    82,    83,    94,    96,   101,   130,   131,   132,
     133,   138,   139,   140,   141,   142,   143,   144,   145,   146,
     147,   148,   149,   150,   151,   152,   155,   156,   157,   158,
     159,   160,   161,   162,   163,   164,   165,   167,   168,   169,
     170,   171,   172,   173,   177,   179,   181,   184,   185,   186,
      71,    67,    68,    69,    78,    72,   114,    71,    74,    76,
      95,    96,    97,   124,   125,   126,   127,    14,    94,   112,
     113,   153,   112,    67,    67,    67,   101,   152,   155,    74,
      74,    74,   133,   138,   138,    67,   152,    74,    95,    97,
     136,   152,    32,   138,   138,   138,   138,   118,    74,    76,
       5,     6,     7,     8,     9,    42,    47,    69,    74,    76,
      79,    84,    85,    86,    80,    81,    30,    41,    29,    40,
      72,    73,    20,    43,    87,    88,    89,     3,    44,    90,
     156,   157,   155,   156,    70,   166,   167,    70,   168,    96,
     174,   176,   177,    67,    68,    14,   182,   183,   185,   100,
      78,   128,   152,   115,    48,   182,    77,   121,   150,   118,
     123,    68,    75,    75,    68,   185,    70,   113,    70,    67,
      65,   152,   175,    67,   175,    75,    68,    75,    68,    75,
      74,    77,   137,   152,    38,    77,   152,   152,   152,   152,
     152,   152,   134,   135,   152,   152,    60,   180,   185,   139,
     139,   139,   140,   140,   141,   141,   142,   142,   142,   142,
     143,   143,   144,   145,   146,   147,   148,   152,    21,   166,
      99,    67,   170,   131,   185,   128,   129,   116,    74,    77,
      69,    76,   125,    95,    74,    75,    75,   139,   152,   152,
      38,    68,    75,    77,    74,    75,    68,    77,    71,   156,
     157,   175,   178,    68,    70,    73,    94,   185,   185,   128,
      77,   121,   175,   156,   157,    75,   152,    74,   129,   152,
     150,    67,    70,   128,   185,    75,    77,    75,    77,   129,
      68,    75,   176,    69,   117,    67,    75,    75,    53,    67,
     156,   157
};

/* YYR1[RULE-NUM] -- Symbol kind of the left-hand side of rule RULE-NUM.  */
static const yytype_uint8 yyr1[] =
{
       0,    91,    92,    92,    93,    93,    93,    94,    94,    94,
      95,    96,    96,    97,    97,    97,    97,    97,    97,    97,
      98,    98,    98,    98,    98,    98,    98,    99,    99,   100,
     100,   101,   101,   101,   101,   101,   101,   101,   101,   101,
     101,   102,   102,   102,   103,   104,   104,   105,   105,   106,
     106,   106,   107,   107,   107,   108,   109,   109,   109,   109,
     110,   110,   111,   112,   112,   113,   113,   115,   114,   116,
     116,   116,   117,   117,   118,   118,   119,   119,   119,   120,
     120,   120,   120,   120,   120,   120,   121,   122,   123,   123,
     123,   124,   124,   125,   125,   126,   126,   127,   127,   128,
     128,   128,   129,   129,   130,   130,   131,   132,   132,   132,
     132,   132,   132,   132,   133,   133,   133,   133,   133,   133,
     134,   134,   135,   135,   136,   136,   137,   137,   138,   138,
     138,   138,   138,   138,   138,   139,   139,   140,   140,   140,
     140,   141,   141,   141,   142,   142,   142,   143,   143,   143,
     143,   143,   144,   144,   144,   145,   145,   146,   146,   147,
     147,   148,   148,   149,   149,   150,   150,   151,   152,   152,
     152,   152,   152,   152,   152,   153,   153,   154,   155,   155,
     156,   156,   156,   156,   156,   156,   156,   156,   157,   157,
     157,   158,   158,   159,   159,   160,   160,   161,   162,   162,
     163,   164,   164,   165,   166,   167,   167,   168,   168,   169,
     169,   170,   171,   171,   171,   172,   172,   173,   174,   174,
     175,   176,   176,   177,   177,   178,   178,   179,   179,   180,
     180,   181,   182,   183,   184,   185,   186,   186,   186,   186,
     186
};

/* YYR2[RULE-NUM] -- Number of symbols on the right-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr2[] =
{
       0,     2,     1,     2,     1,     1,     1,     2,     3,     2,
       2,     1,     2,     1,     2,     2,     2,     2,     2,     2,
       1,     2,     2,     2,     2,     2,     2,     1,     3,     1,
       3,     1,     2,     2,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     4,     4,     1,     1,     2,     4,     4,     2,
       1,     1,     1,     1,     2,     1,     1,     0,     4,     0,
       2,     5,     0,     2,     1,     2,     1,     3,     6,     1,
       1,     3,     4,     3,     3,     3,     1,     2,     0,     4,
       3,     1,     3,     2,     4,     0,     1,     1,     3,     1,
       3,     4,     1,     3,     1,     3,     1,     1,     1,     3,
       3,     4,     6,     7,     1,     2,     2,     3,     4,     4,
       0,     1,     1,     3,     3,     3,     1,     3,     1,     2,
       2,     2,     2,     2,     2,     1,     4,     1,     3,     3,
       3,     1,     3,     3,     1,     3,     3,     1,     3,     3,
       3,     3,     1,     3,     3,     1,     3,     1,     3,     1,
       3,     1,     3,     1,     3,     1,     5,     1,     1,     3,
       3,     3,     3,     3,     3,     3,     2,     3,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     2,     1,     1,
       2,     3,     6,     2,     3,     2,     2,     4,     2,     4,
       4,     3,     2,     1,     1,     1,     2,     1,     1,     2,
       1,     1,     5,     7,     8,     5,     8,     2,     1,     2,
       1,     1,     0,     1,     3,     1,     0,     3,     2,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1
};


enum { YYENOMEM = -2 };

#define yyerrok         (yyerrstatus = 0)
#define yyclearin       (yychar = YYEMPTY)

#define YYACCEPT        goto yyacceptlab
#define YYABORT         goto yyabortlab
#define YYERROR         goto yyerrorlab
#define YYNOMEM         goto yyexhaustedlab


#define YYRECOVERING()  (!!yyerrstatus)

#define YYBACKUP(Token, Value)                                    \
  do                                                              \
    if (yychar == YYEMPTY)                                        \
      {                                                           \
        yychar = (Token);                                         \
        yylval = (Value);                                         \
        YYPOPSTACK (yylen);                                       \
        yystate = *yyssp;                                         \
        goto yybackup;                                            \
      }                                                           \
    else                                                          \
      {                                                           \
        yyerror (YY_("syntax error: cannot back up")); \
        YYERROR;                                                  \
      }                                                           \
  while (0)

/* Backward compatibility with an undocumented macro.
   Use YYerror or YYUNDEF. */
#define YYERRCODE YYUNDEF


/* Enable debugging if requested.  */
#if YYDEBUG

# ifndef YYFPRINTF
#  include <stdio.h> /* INFRINGES ON USER NAME SPACE */
#  define YYFPRINTF fprintf
# endif

# define YYDPRINTF(Args)                        \
do {                                            \
  if (yydebug)                                  \
    YYFPRINTF Args;                             \
} while (0)




# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)                    \
do {                                                                      \
  if (yydebug)                                                            \
    {                                                                     \
      YYFPRINTF (stderr, "%s ", Title);                                   \
      yy_symbol_print (stderr,                                            \
                  Kind, Value); \
      YYFPRINTF (stderr, "\n");                                           \
    }                                                                     \
} while (0)


/*-----------------------------------.
| Print this symbol's value on YYO.  |
`-----------------------------------*/

static void
yy_symbol_value_print (FILE *yyo,
                       yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep)
{
  FILE *yyoutput = yyo;
  YY_USE (yyoutput);
  if (!yyvaluep)
    return;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}


/*---------------------------.
| Print this symbol on YYO.  |
`---------------------------*/

static void
yy_symbol_print (FILE *yyo,
                 yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep)
{
  YYFPRINTF (yyo, "%s %s (",
             yykind < YYNTOKENS ? "token" : "nterm", yysymbol_name (yykind));

  yy_symbol_value_print (yyo, yykind, yyvaluep);
  YYFPRINTF (yyo, ")");
}

/*------------------------------------------------------------------.
| yy_stack_print -- Print the state stack from its BOTTOM up to its |
| TOP (included).                                                   |
`------------------------------------------------------------------*/

static void
yy_stack_print (yy_state_t *yybottom, yy_state_t *yytop)
{
  YYFPRINTF (stderr, "Stack now");
  for (; yybottom <= yytop; yybottom++)
    {
      int yybot = *yybottom;
      YYFPRINTF (stderr, " %d", yybot);
    }
  YYFPRINTF (stderr, "\n");
}

# define YY_STACK_PRINT(Bottom, Top)                            \
do {                                                            \
  if (yydebug)                                                  \
    yy_stack_print ((Bottom), (Top));                           \
} while (0)


/*------------------------------------------------.
| Report that the YYRULE is going to be reduced.  |
`------------------------------------------------*/

static void
yy_reduce_print (yy_state_t *yyssp, YYSTYPE *yyvsp,
                 int yyrule)
{
  int yylno = yyrline[yyrule];
  int yynrhs = yyr2[yyrule];
  int yyi;
  YYFPRINTF (stderr, "Reducing stack by rule %d (line %d):\n",
             yyrule - 1, yylno);
  /* The symbols being reduced.  */
  for (yyi = 0; yyi < yynrhs; yyi++)
    {
      YYFPRINTF (stderr, "   $%d = ", yyi + 1);
      yy_symbol_print (stderr,
                       YY_ACCESSING_SYMBOL (+yyssp[yyi + 1 - yynrhs]),
                       &yyvsp[(yyi + 1) - (yynrhs)]);
      YYFPRINTF (stderr, "\n");
    }
}

# define YY_REDUCE_PRINT(Rule)          \
do {                                    \
  if (yydebug)                          \
    yy_reduce_print (yyssp, yyvsp, Rule); \
} while (0)

/* Nonzero means print parse trace.  It is left uninitialized so that
   multiple parsers can coexist.  */
int yydebug;
#else /* !YYDEBUG */
# define YYDPRINTF(Args) ((void) 0)
# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)
# define YY_STACK_PRINT(Bottom, Top)
# define YY_REDUCE_PRINT(Rule)
#endif /* !YYDEBUG */


/* YYINITDEPTH -- initial size of the parser's stacks.  */
#ifndef YYINITDEPTH
# define YYINITDEPTH 200
#endif

/* YYMAXDEPTH -- maximum size the stacks can grow to (effective only
   if the built-in stack extension method is used).

   Do not make this value too large; the results are undefined if
   YYSTACK_ALLOC_MAXIMUM < YYSTACK_BYTES (YYMAXDEPTH)
   evaluated with infinite-precision integer arithmetic.  */

#ifndef YYMAXDEPTH
# define YYMAXDEPTH 10000
#endif






/*-----------------------------------------------.
| Release the memory associated to this symbol.  |
`-----------------------------------------------*/

static void
yydestruct (const char *yymsg,
            yysymbol_kind_t yykind, YYSTYPE *yyvaluep)
{
  YY_USE (yyvaluep);
  if (!yymsg)
    yymsg = "Deleting";
  YY_SYMBOL_PRINT (yymsg, yykind, yyvaluep, yylocationp);

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}


/* Lookahead token kind.  */
int yychar;

/* The semantic value of the lookahead symbol.  */
YYSTYPE yylval;
/* Number of syntax errors so far.  */
int yynerrs;




/*----------.
| yyparse.  |
`----------*/

int
yyparse (void)
{
    yy_state_fast_t yystate = 0;
    /* Number of tokens to shift before error messages enabled.  */
    int yyerrstatus = 0;

    /* Refer to the stacks through separate pointers, to allow yyoverflow
       to reallocate them elsewhere.  */

    /* Their size.  */
    YYPTRDIFF_T yystacksize = YYINITDEPTH;

    /* The state stack: array, bottom, top.  */
    yy_state_t yyssa[YYINITDEPTH];
    yy_state_t *yyss = yyssa;
    yy_state_t *yyssp = yyss;

    /* The semantic value stack: array, bottom, top.  */
    YYSTYPE yyvsa[YYINITDEPTH];
    YYSTYPE *yyvs = yyvsa;
    YYSTYPE *yyvsp = yyvs;

  int yyn;
  /* The return value of yyparse.  */
  int yyresult;
  /* Lookahead symbol kind.  */
  yysymbol_kind_t yytoken = YYSYMBOL_YYEMPTY;
  /* The variables used to return semantic value and location from the
     action routines.  */
  YYSTYPE yyval;



#define YYPOPSTACK(N)   (yyvsp -= (N), yyssp -= (N))

  /* The number of symbols on the RHS of the reduced rule.
     Keep to zero when no symbol should be popped.  */
  int yylen = 0;

  YYDPRINTF ((stderr, "Starting parse\n"));

  yychar = YYEMPTY; /* Cause a token to be read.  */

  goto yysetstate;


/*------------------------------------------------------------.
| yynewstate -- push a new state, which is found in yystate.  |
`------------------------------------------------------------*/
yynewstate:
  /* In all cases, when you get here, the value and location stacks
     have just been pushed.  So pushing a state here evens the stacks.  */
  yyssp++;


/*--------------------------------------------------------------------.
| yysetstate -- set current state (the top of the stack) to yystate.  |
`--------------------------------------------------------------------*/
yysetstate:
  YYDPRINTF ((stderr, "Entering state %d\n", yystate));
  YY_ASSERT (0 <= yystate && yystate < YYNSTATES);
  YY_IGNORE_USELESS_CAST_BEGIN
  *yyssp = YY_CAST (yy_state_t, yystate);
  YY_IGNORE_USELESS_CAST_END
  YY_STACK_PRINT (yyss, yyssp);

  if (yyss + yystacksize - 1 <= yyssp)
#if !defined yyoverflow && !defined YYSTACK_RELOCATE
    YYNOMEM;
#else
    {
      /* Get the current used size of the three stacks, in elements.  */
      YYPTRDIFF_T yysize = yyssp - yyss + 1;

# if defined yyoverflow
      {
        /* Give user a chance to reallocate the stack.  Use copies of
           these so that the &'s don't force the real ones into
           memory.  */
        yy_state_t *yyss1 = yyss;
        YYSTYPE *yyvs1 = yyvs;

        /* Each stack pointer address is followed by the size of the
           data in use in that stack, in bytes.  This used to be a
           conditional around just the two extra args, but that might
           be undefined if yyoverflow is a macro.  */
        yyoverflow (YY_("memory exhausted"),
                    &yyss1, yysize * YYSIZEOF (*yyssp),
                    &yyvs1, yysize * YYSIZEOF (*yyvsp),
                    &yystacksize);
        yyss = yyss1;
        yyvs = yyvs1;
      }
# else /* defined YYSTACK_RELOCATE */
      /* Extend the stack our own way.  */
      if (YYMAXDEPTH <= yystacksize)
        YYNOMEM;
      yystacksize *= 2;
      if (YYMAXDEPTH < yystacksize)
        yystacksize = YYMAXDEPTH;

      {
        yy_state_t *yyss1 = yyss;
        union yyalloc *yyptr =
          YY_CAST (union yyalloc *,
                   YYSTACK_ALLOC (YY_CAST (YYSIZE_T, YYSTACK_BYTES (yystacksize))));
        if (! yyptr)
          YYNOMEM;
        YYSTACK_RELOCATE (yyss_alloc, yyss);
        YYSTACK_RELOCATE (yyvs_alloc, yyvs);
#  undef YYSTACK_RELOCATE
        if (yyss1 != yyssa)
          YYSTACK_FREE (yyss1);
      }
# endif

      yyssp = yyss + yysize - 1;
      yyvsp = yyvs + yysize - 1;

      YY_IGNORE_USELESS_CAST_BEGIN
      YYDPRINTF ((stderr, "Stack size increased to %ld\n",
                  YY_CAST (long, yystacksize)));
      YY_IGNORE_USELESS_CAST_END

      if (yyss + yystacksize - 1 <= yyssp)
        YYABORT;
    }
#endif /* !defined yyoverflow && !defined YYSTACK_RELOCATE */


  if (yystate == YYFINAL)
    YYACCEPT;

  goto yybackup;


/*-----------.
| yybackup.  |
`-----------*/
yybackup:
  /* Do appropriate processing given the current state.  Read a
     lookahead token if we need one and don't already have one.  */

  /* First try to decide what to do without reference to lookahead token.  */
  yyn = yypact[yystate];
  if (yypact_value_is_default (yyn))
    goto yydefault;

  /* Not known => get a lookahead token if don't already have one.  */

  /* YYCHAR is either empty, or end-of-input, or a valid lookahead.  */
  if (yychar == YYEMPTY)
    {
      YYDPRINTF ((stderr, "Reading a token\n"));
      yychar = yylex ();
    }

  if (yychar <= YYEOF)
    {
      yychar = YYEOF;
      yytoken = YYSYMBOL_YYEOF;
      YYDPRINTF ((stderr, "Now at end of input.\n"));
    }
  else if (yychar == YYerror)
    {
      /* The scanner already issued an error message, process directly
         to error recovery.  But do not keep the error token as
         lookahead, it is too special and may lead us to an endless
         loop in error recovery. */
      yychar = YYUNDEF;
      yytoken = YYSYMBOL_YYerror;
      goto yyerrlab1;
    }
  else
    {
      yytoken = YYTRANSLATE (yychar);
      YY_SYMBOL_PRINT ("Next token is", yytoken, &yylval, &yylloc);
    }

  /* If the proper action on seeing token YYTOKEN is to reduce or to
     detect an error, take that action.  */
  yyn += yytoken;
  if (yyn < 0 || YYLAST < yyn || yycheck[yyn] != yytoken)
    goto yydefault;
  yyn = yytable[yyn];
  if (yyn <= 0)
    {
      if (yytable_value_is_error (yyn))
        goto yyerrlab;
      yyn = -yyn;
      goto yyreduce;
    }

  /* Count tokens shifted since error; after three, turn off error
     status.  */
  if (yyerrstatus)
    yyerrstatus--;

  /* Shift the lookahead token.  */
  YY_SYMBOL_PRINT ("Shifting", yytoken, &yylval, &yylloc);
  yystate = yyn;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END

  /* Discard the shifted token.  */
  yychar = YYEMPTY;
  goto yynewstate;


/*-----------------------------------------------------------.
| yydefault -- do the default action for the current state.  |
`-----------------------------------------------------------*/
yydefault:
  yyn = yydefact[yystate];
  if (yyn == 0)
    goto yyerrlab;
  goto yyreduce;


/*-----------------------------.
| yyreduce -- do a reduction.  |
`-----------------------------*/
yyreduce:
  /* yyn is the number of a rule to reduce with.  */
  yylen = yyr2[yyn];

  /* If YYLEN is nonzero, implement the default value of the action:
     '$$ = $1'.

     Otherwise, the following line sets YYVAL to garbage.
     This behavior is undocumented and Bison
     users should not rely upon it.  Assigning to YYVAL
     unconditionally makes the parser a bit smaller, and it avoids a
     GCC warning that YYVAL may be used uninitialized.  */
  yyval = yyvsp[1-yylen];


  YY_REDUCE_PRINT (yyn);
  switch (yyn)
    {
  case 4: /* external_declaration: declaration  */
#line 264 "parser.y"
                              { (yyval.dummy) = GlobalInitStatements(CurrentScope, (yyvsp[0].sc_stmt)); }
#line 1915 "parser.c"
    break;

  case 6: /* external_declaration: ';'  */
#line 267 "parser.y"
                              { (yyval.dummy) = 0; }
#line 1921 "parser.c"
    break;

  case 7: /* declaration: declaration_specifiers ';'  */
#line 271 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 1927 "parser.c"
    break;

  case 8: /* declaration: declaration_specifiers init_declarator_list ';'  */
#line 273 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[-1].sc_stmt); }
#line 1933 "parser.c"
    break;

  case 9: /* declaration: ERROR_SY ';'  */
#line 275 "parser.y"
                              { RecordErrorPos(Cg->tokenLoc); (yyval.sc_stmt) = NULL; }
#line 1939 "parser.c"
    break;

  case 10: /* abstract_declaration: abstract_declaration_specifiers abstract_declarator  */
#line 279 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[0].sc_decl); }
#line 1945 "parser.c"
    break;

  case 11: /* declaration_specifiers: abstract_declaration_specifiers  */
#line 286 "parser.y"
                              { (yyval.sc_type) = (yyvsp[0].sc_type); }
#line 1951 "parser.c"
    break;

  case 12: /* declaration_specifiers: TYPEDEF_SY abstract_declaration_specifiers  */
#line 288 "parser.y"
                              { SetTypeMisc(Cg->tokenLoc, &CurrentDeclTypeSpecs, TYPE_MISC_TYPEDEF); (yyval.sc_type) = (yyvsp[0].sc_type); }
#line 1957 "parser.c"
    break;

  case 13: /* abstract_declaration_specifiers: abstract_declaration_specifiers2  */
#line 293 "parser.y"
                              { (yyval.sc_type) = (yyvsp[0].sc_type); }
#line 1963 "parser.c"
    break;

  case 14: /* abstract_declaration_specifiers: type_qualifier abstract_declaration_specifiers  */
#line 295 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1969 "parser.c"
    break;

  case 15: /* abstract_declaration_specifiers: storage_class abstract_declaration_specifiers  */
#line 297 "parser.y"
                              { SetStorageClass(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1975 "parser.c"
    break;

  case 16: /* abstract_declaration_specifiers: type_domain abstract_declaration_specifiers  */
#line 299 "parser.y"
                              { SetTypeDomain(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1981 "parser.c"
    break;

  case 17: /* abstract_declaration_specifiers: in_out abstract_declaration_specifiers  */
#line 301 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1987 "parser.c"
    break;

  case 18: /* abstract_declaration_specifiers: function_specifier abstract_declaration_specifiers  */
#line 303 "parser.y"
                              { SetTypeMisc(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1993 "parser.c"
    break;

  case 19: /* abstract_declaration_specifiers: PACKED_SY abstract_declaration_specifiers  */
#line 305 "parser.y"
                              { SetTypePacked(Cg->tokenLoc, &CurrentDeclTypeSpecs); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1999 "parser.c"
    break;

  case 20: /* abstract_declaration_specifiers2: type_specifier  */
#line 310 "parser.y"
                              { (yyval.sc_type) = *SetDType(&CurrentDeclTypeSpecs, (yyvsp[0].sc_ptype)); }
#line 2005 "parser.c"
    break;

  case 21: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 type_qualifier  */
#line 312 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2011 "parser.c"
    break;

  case 22: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 storage_class  */
#line 314 "parser.y"
                              { SetStorageClass(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2017 "parser.c"
    break;

  case 23: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 type_domain  */
#line 316 "parser.y"
                              { SetTypeDomain(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2023 "parser.c"
    break;

  case 24: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 in_out  */
#line 318 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2029 "parser.c"
    break;

  case 25: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 function_specifier  */
#line 320 "parser.y"
                              { SetTypeMisc(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2035 "parser.c"
    break;

  case 26: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 PACKED_SY  */
#line 322 "parser.y"
                              { SetTypePacked(Cg->tokenLoc, &CurrentDeclTypeSpecs); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2041 "parser.c"
    break;

  case 27: /* init_declarator_list: init_declarator  */
#line 326 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2047 "parser.c"
    break;

  case 28: /* init_declarator_list: init_declarator_list ',' init_declarator  */
#line 328 "parser.y"
                              { (yyval.sc_stmt) = AddStmt((yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2053 "parser.c"
    break;

  case 29: /* init_declarator: declarator  */
#line 332 "parser.y"
                              { (yyval.sc_stmt) = Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_decl), NULL); }
#line 2059 "parser.c"
    break;

  case 30: /* init_declarator: declarator '=' initializer  */
#line 334 "parser.y"
                              { (yyval.sc_stmt) = Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[0].sc_expr)); }
#line 2065 "parser.c"
    break;

  case 31: /* type_specifier: INT_SY  */
#line 342 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, INT_SY); }
#line 2071 "parser.c"
    break;

  case 32: /* type_specifier: UNSIGNED_SY INT_SY  */
#line 344 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, INT_SY); }
#line 2077 "parser.c"
    break;

  case 33: /* type_specifier: UNSIGNED_SY type_identifier  */
#line 346 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, (yyvsp[0].sc_ident));
                                if (GetBase((yyval.sc_ptype)) != TYPE_BASE_INT)
                                    SemanticParseError(Cg->tokenLoc, ERROR_S_TYPE_NAME_EXPECTED,
                                                       GetAtomString(atable, (yyvsp[0].sc_ident)));
                              }
#line 2087 "parser.c"
    break;

  case 34: /* type_specifier: FLOAT_SY  */
#line 352 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, FLOAT_SY); }
#line 2093 "parser.c"
    break;

  case 35: /* type_specifier: VOID_SY  */
#line 354 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, VOID_SY); }
#line 2099 "parser.c"
    break;

  case 36: /* type_specifier: BOOLEAN_SY  */
#line 356 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, BOOLEAN_SY); }
#line 2105 "parser.c"
    break;

  case 37: /* type_specifier: TEXOBJ_SY  */
#line 358 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, TEXOBJ_SY); }
#line 2111 "parser.c"
    break;

  case 38: /* type_specifier: struct_or_connector_specifier  */
#line 360 "parser.y"
                              { (yyval.sc_ptype) = (yyvsp[0].sc_ptype); }
#line 2117 "parser.c"
    break;

  case 39: /* type_specifier: type_identifier  */
#line 362 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, (yyvsp[0].sc_ident)); }
#line 2123 "parser.c"
    break;

  case 40: /* type_specifier: error  */
#line 364 "parser.y"
                              { 
                                SemanticParseError(Cg->tokenLoc, ERROR_S_TYPE_NAME_EXPECTED,
                                                   GetAtomString(atable, Cg->mostRecentToken /* yychar */));
                                (yyval.sc_ptype) = UndefinedType;
                              }
#line 2133 "parser.c"
    break;

  case 41: /* type_qualifier: CONST_SY  */
#line 376 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_CONST; }
#line 2139 "parser.c"
    break;

  case 42: /* type_qualifier: ROW_MAJOR_SY  */
#line 378 "parser.y"
                              { (yyval.sc_int) = 0; }
#line 2145 "parser.c"
    break;

  case 43: /* type_qualifier: COLUMN_MAJOR_SY  */
#line 380 "parser.y"
                              { SemanticError(Cg->tokenLoc, ERROR___COLUMN_MAJOR); (yyval.sc_int) = 0; }
#line 2151 "parser.c"
    break;

  case 44: /* type_domain: UNIFORM_SY  */
#line 388 "parser.y"
                              { (yyval.sc_int) = TYPE_DOMAIN_UNIFORM; }
#line 2157 "parser.c"
    break;

  case 45: /* storage_class: STATIC_SY  */
#line 396 "parser.y"
                              { (yyval.sc_int) = (int) SC_STATIC; }
#line 2163 "parser.c"
    break;

  case 46: /* storage_class: EXTERN_SY  */
#line 398 "parser.y"
                              { (yyval.sc_int) = (int) SC_EXTERN; }
#line 2169 "parser.c"
    break;

  case 47: /* function_specifier: INLINE_SY  */
#line 406 "parser.y"
                              { (yyval.sc_int) = TYPE_MISC_INLINE; }
#line 2175 "parser.c"
    break;

  case 48: /* function_specifier: INTERNAL_SY  */
#line 408 "parser.y"
                              { (yyval.sc_int) = TYPE_MISC_INTERNAL; }
#line 2181 "parser.c"
    break;

  case 49: /* in_out: IN_SY  */
#line 416 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_IN; }
#line 2187 "parser.c"
    break;

  case 50: /* in_out: OUT_SY  */
#line 418 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_OUT; }
#line 2193 "parser.c"
    break;

  case 51: /* in_out: INOUT_SY  */
#line 420 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_INOUT; }
#line 2199 "parser.c"
    break;

  case 52: /* struct_or_connector_specifier: struct_or_connector_header struct_compound_header struct_declaration_list '}'  */
#line 429 "parser.y"
                              { (yyval.sc_ptype) = SetStructMembers(Cg->tokenLoc, (yyvsp[-3].sc_ptype), PopScope()); CheckImplements(Cg->tokenLoc, (yyval.sc_ptype)); }
#line 2205 "parser.c"
    break;

  case 53: /* struct_or_connector_specifier: untagged_struct_header struct_compound_header struct_declaration_list '}'  */
#line 431 "parser.y"
                              { (yyval.sc_ptype) = SetStructMembers(Cg->tokenLoc, (yyvsp[-3].sc_ptype), PopScope()); }
#line 2211 "parser.c"
    break;

  case 54: /* struct_or_connector_specifier: struct_or_connector_header  */
#line 433 "parser.y"
                              { (yyval.sc_ptype) = (yyvsp[0].sc_ptype); }
#line 2217 "parser.c"
    break;

  case 55: /* struct_compound_header: compound_header  */
#line 437 "parser.y"
                              { /* $0: the struct's header; its members are known (to its methods) at once */
                                CurrentScope->IsStructScope = 1;
                                CurrentScope->structType = (yyvsp[-1].sc_ptype);
                                if ((yyvsp[-1].sc_ptype) && IsCategory((yyvsp[-1].sc_ptype), TYPE_CATEGORY_STRUCT) && !(yyvsp[-1].sc_ptype)->str.members)
                                    (yyvsp[-1].sc_ptype)->str.members = CurrentScope;
                                (yyval.dummy) = (yyvsp[0].dummy); }
#line 2228 "parser.c"
    break;

  case 56: /* struct_or_connector_header: STRUCT_SY struct_identifier  */
#line 447 "parser.y"
                              { (yyval.sc_ptype) = StructHeader(Cg->tokenLoc, CurrentScope, 0, (yyvsp[0].sc_ident)); }
#line 2234 "parser.c"
    break;

  case 57: /* struct_or_connector_header: STRUCT_SY struct_identifier ':' semantics_identifier  */
#line 449 "parser.y"
                              { (yyval.sc_ptype) = StructHeader(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_ident), (yyvsp[-2].sc_ident)); }
#line 2240 "parser.c"
    break;

  case 58: /* struct_or_connector_header: STRUCT_SY struct_identifier ':' type_identifier  */
#line 451 "parser.y"
                              { (yyval.sc_ptype) = ImplementsHeader(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_ident), (yyvsp[-2].sc_ident)); }
#line 2246 "parser.c"
    break;

  case 59: /* struct_or_connector_header: INTERFACE_SY struct_identifier  */
#line 453 "parser.y"
                              { (yyval.sc_ptype) = InterfaceHeader(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_ident)); }
#line 2252 "parser.c"
    break;

  case 62: /* untagged_struct_header: STRUCT_SY  */
#line 461 "parser.y"
                              { (yyval.sc_ptype) = StructHeader(Cg->tokenLoc, CurrentScope, 0, 0); }
#line 2258 "parser.c"
    break;

  case 65: /* struct_declaration: declaration  */
#line 469 "parser.y"
                            { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2264 "parser.c"
    break;

  case 66: /* struct_declaration: function_definition  */
#line 471 "parser.y"
                            { EndMethodDefinition(); (yyval.sc_stmt) = NULL; }
#line 2270 "parser.c"
    break;

  case 67: /* $@1: %empty  */
#line 489 "parser.y"
                              { PushScope(NewScope()); }
#line 2276 "parser.c"
    break;

  case 68: /* annotation: '<' $@1 annotation_decl_list '>'  */
#line 490 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[-1].sc_stmt); PopScope(); }
#line 2282 "parser.c"
    break;

  case 69: /* annotation_decl_list: %empty  */
#line 494 "parser.y"
                              { (yyval.sc_stmt) = 0; }
#line 2288 "parser.c"
    break;

  case 71: /* annotation_decl_list: annotation_decl_list identifier identifier annotation_string ';'  */
#line 497 "parser.y"
                              { StringAnnotation(Cg->tokenLoc, (yyvsp[-3].sc_ident)); (yyval.sc_stmt) = (yyvsp[-4].sc_stmt); }
#line 2294 "parser.c"
    break;

  case 74: /* declarator: semantic_declarator  */
#line 509 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[0].sc_decl); }
#line 2300 "parser.c"
    break;

  case 75: /* declarator: semantic_declarator annotation  */
#line 511 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[-1].sc_decl); }
#line 2306 "parser.c"
    break;

  case 76: /* semantic_declarator: basic_declarator  */
#line 515 "parser.y"
                              { (yyval.sc_decl) = Declarator(Cg->tokenLoc, (yyvsp[0].sc_decl), 0); }
#line 2312 "parser.c"
    break;

  case 77: /* semantic_declarator: basic_declarator ':' semantics_identifier  */
#line 517 "parser.y"
                              { (yyval.sc_decl) = Declarator(Cg->tokenLoc, (yyvsp[-2].sc_decl), (yyvsp[0].sc_ident)); }
#line 2318 "parser.c"
    break;

  case 78: /* semantic_declarator: basic_declarator ':' REGISTER_SY '(' identifier ')'  */
#line 519 "parser.y"
                              { (yyval.sc_decl) = Declarator(Cg->tokenLoc, (yyvsp[-5].sc_decl), RegisterSemantic(Cg->tokenLoc, (yyvsp[-1].sc_ident))); }
#line 2324 "parser.c"
    break;

  case 79: /* basic_declarator: identifier  */
#line 523 "parser.y"
                              { (yyval.sc_decl) = NewDeclNode(Cg->tokenLoc, (yyvsp[0].sc_ident), &CurrentDeclTypeSpecs); }
#line 2330 "parser.c"
    break;

  case 80: /* basic_declarator: TYPEIDENT_SY  */
#line 525 "parser.y"
                              { (yyval.sc_decl) = NewDeclNode(Cg->tokenLoc, (yyvsp[0].sc_ident), &CurrentDeclTypeSpecs); }
#line 2336 "parser.c"
    break;

  case 81: /* basic_declarator: type_identifier COLONCOLON_SY identifier  */
#line 527 "parser.y"
                              { (yyval.sc_decl) = MethodDeclarator(Cg->tokenLoc, (yyvsp[-2].sc_ident), (yyvsp[0].sc_ident)); }
#line 2342 "parser.c"
    break;

  case 82: /* basic_declarator: basic_declarator '[' array_size ']'  */
#line 529 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-3].sc_decl), (yyvsp[-1].sc_int), 0); }
#line 2348 "parser.c"
    break;

  case 83: /* basic_declarator: basic_declarator '[' ']'  */
#line 531 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-2].sc_decl), 0 , 1); }
#line 2354 "parser.c"
    break;

  case 84: /* basic_declarator: function_decl_header parameter_list ')'  */
#line 533 "parser.y"
                              { (yyval.sc_decl) = SetFunTypeParams(CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[-1].sc_decl), (yyvsp[-1].sc_decl)); }
#line 2360 "parser.c"
    break;

  case 85: /* basic_declarator: function_decl_header abstract_parameter_list ')'  */
#line 535 "parser.y"
                              { (yyval.sc_decl) = SetFunTypeParams(CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[-1].sc_decl), NULL); }
#line 2366 "parser.c"
    break;

  case 86: /* array_size: conditional_expression  */
#line 539 "parser.y"
                              { (yyval.sc_int) = ArraySize(Cg->tokenLoc, (yyvsp[0].sc_expr)); }
#line 2372 "parser.c"
    break;

  case 87: /* function_decl_header: basic_declarator '('  */
#line 543 "parser.y"
                              { (yyval.sc_decl) = FunctionDeclHeader(&(yyvsp[-1].sc_decl)->loc, CurrentScope, (yyvsp[-1].sc_decl)); }
#line 2378 "parser.c"
    break;

  case 88: /* abstract_declarator: %empty  */
#line 547 "parser.y"
                              { (yyval.sc_decl) = NewDeclNode(Cg->tokenLoc, 0, &CurrentDeclTypeSpecs); }
#line 2384 "parser.c"
    break;

  case 89: /* abstract_declarator: abstract_declarator '[' array_size ']'  */
#line 549 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-3].sc_decl), (yyvsp[-1].sc_int), 0); }
#line 2390 "parser.c"
    break;

  case 90: /* abstract_declarator: abstract_declarator '[' ']'  */
#line 551 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-2].sc_decl), 0 , 1); }
#line 2396 "parser.c"
    break;

  case 91: /* parameter_list: parameter_declaration  */
#line 568 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[0].sc_decl); }
#line 2402 "parser.c"
    break;

  case 92: /* parameter_list: parameter_list ',' parameter_declaration  */
#line 570 "parser.y"
                              { (yyval.sc_decl) = AddDecl((yyvsp[-2].sc_decl), (yyvsp[0].sc_decl)); }
#line 2408 "parser.c"
    break;

  case 93: /* parameter_declaration: declaration_specifiers declarator  */
#line 574 "parser.y"
                              { (yyval.sc_decl) = Param_Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_decl), NULL); }
#line 2414 "parser.c"
    break;

  case 94: /* parameter_declaration: declaration_specifiers declarator '=' initializer  */
#line 576 "parser.y"
                              { (yyval.sc_decl) = Param_Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[0].sc_expr)); }
#line 2420 "parser.c"
    break;

  case 95: /* abstract_parameter_list: %empty  */
#line 580 "parser.y"
                              { (yyval.sc_decl) = NULL; }
#line 2426 "parser.c"
    break;

  case 97: /* non_empty_abstract_parameter_list: abstract_declaration  */
#line 585 "parser.y"
                              {
                                if (IsVoid(&(yyvsp[0].sc_decl)->type.type))
                                    CurrentScope->HasVoidParameter = 1;
                                (yyval.sc_decl) = (yyvsp[0].sc_decl);
                              }
#line 2436 "parser.c"
    break;

  case 98: /* non_empty_abstract_parameter_list: non_empty_abstract_parameter_list ',' abstract_declaration  */
#line 591 "parser.y"
                              {
                                if (CurrentScope->HasVoidParameter || IsVoid(&(yyvsp[-2].sc_decl)->type.type)) {
                                    SemanticError(Cg->tokenLoc, ERROR___VOID_NOT_ONLY_PARAM);
                                }
                                (yyval.sc_decl) = AddDecl((yyvsp[-2].sc_decl), (yyvsp[0].sc_decl));
                              }
#line 2447 "parser.c"
    break;

  case 99: /* initializer: expression  */
#line 604 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[0].sc_expr)); }
#line 2453 "parser.c"
    break;

  case 100: /* initializer: '{' initializer_list '}'  */
#line 606 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[-1].sc_expr)); }
#line 2459 "parser.c"
    break;

  case 101: /* initializer: '{' initializer_list ',' '}'  */
#line 608 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[-2].sc_expr)); }
#line 2465 "parser.c"
    break;

  case 102: /* initializer_list: initializer  */
#line 612 "parser.y"
                              { (yyval.sc_expr) = InitializerList(Cg->tokenLoc, (yyvsp[0].sc_expr), NULL); }
#line 2471 "parser.c"
    break;

  case 103: /* initializer_list: initializer_list ',' initializer  */
#line 614 "parser.y"
                              { (yyval.sc_expr) = InitializerList(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2477 "parser.c"
    break;

  case 104: /* variable: basic_variable  */
#line 626 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[0].sc_expr); }
#line 2483 "parser.c"
    break;

  case 105: /* variable: scope_identifier COLONCOLON_SY basic_variable  */
#line 628 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[0].sc_expr); }
#line 2489 "parser.c"
    break;

  case 106: /* basic_variable: variable_identifier  */
#line 632 "parser.y"
                              { (yyval.sc_expr) = BasicVariable(Cg->tokenLoc, (yyvsp[0].sc_ident)); }
#line 2495 "parser.c"
    break;

  case 109: /* primary_expression: '(' expression ')'  */
#line 642 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[-1].sc_expr); }
#line 2501 "parser.c"
    break;

  case 110: /* primary_expression: '(' comma_expression ')'  */
#line 644 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[-1].sc_expr); }
#line 2507 "parser.c"
    break;

  case 111: /* primary_expression: type_specifier '(' expression_list ')'  */
#line 646 "parser.y"
                              { (yyval.sc_expr) = NewVectorConstructor(Cg->tokenLoc, (yyvsp[-3].sc_ptype), (yyvsp[-1].sc_expr)); }
#line 2513 "parser.c"
    break;

  case 112: /* primary_expression: type_specifier '[' ']' '(' initializer_list ')'  */
#line 648 "parser.y"
                              { (yyval.sc_expr) = NewArrayConstructor(Cg->tokenLoc, (yyvsp[-5].sc_ptype), 0, (yyvsp[-1].sc_expr)); }
#line 2519 "parser.c"
    break;

  case 113: /* primary_expression: type_specifier '[' INTCONST_SY ']' '(' initializer_list ')'  */
#line 650 "parser.y"
                              { (yyval.sc_expr) = NewArrayConstructor(Cg->tokenLoc, (yyvsp[-6].sc_ptype), (yyvsp[-4].sc_int), (yyvsp[-1].sc_expr)); }
#line 2525 "parser.c"
    break;

  case 115: /* postfix_expression: postfix_expression PLUSPLUS_SY  */
#line 659 "parser.y"
                              { (yyval.sc_expr) = NewIncDecOperator(POSTINC_OP, (yyvsp[-1].sc_expr)); }
#line 2531 "parser.c"
    break;

  case 116: /* postfix_expression: postfix_expression MINUSMINUS_SY  */
#line 661 "parser.y"
                              { (yyval.sc_expr) = NewIncDecOperator(POSTDEC_OP, (yyvsp[-1].sc_expr)); }
#line 2537 "parser.c"
    break;

  case 117: /* postfix_expression: postfix_expression '.' member_identifier  */
#line 663 "parser.y"
                              { (yyval.sc_expr) = NewMemberSelectorOrSwizzleOrWriteMaskOperator(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_ident)); }
#line 2543 "parser.c"
    break;

  case 118: /* postfix_expression: postfix_expression '[' expression ']'  */
#line 665 "parser.y"
                              { (yyval.sc_expr) = NewIndexOperator(Cg->tokenLoc, (yyvsp[-3].sc_expr), (yyvsp[-1].sc_expr)); }
#line 2549 "parser.c"
    break;

  case 119: /* postfix_expression: postfix_expression '(' actual_argument_list ')'  */
#line 667 "parser.y"
                              { (yyval.sc_expr) = NewFunctionCallOperator(Cg->tokenLoc, (yyvsp[-3].sc_expr), (yyvsp[-1].sc_expr)); }
#line 2555 "parser.c"
    break;

  case 120: /* actual_argument_list: %empty  */
#line 671 "parser.y"
                                { (yyval.sc_expr) = NULL; }
#line 2561 "parser.c"
    break;

  case 122: /* non_empty_argument_list: expression  */
#line 676 "parser.y"
                              { (yyval.sc_expr) = ArgumentList(Cg->tokenLoc, NULL, (yyvsp[0].sc_expr)); }
#line 2567 "parser.c"
    break;

  case 123: /* non_empty_argument_list: non_empty_argument_list ',' expression  */
#line 678 "parser.y"
                              { (yyval.sc_expr) = ArgumentList(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2573 "parser.c"
    break;

  case 124: /* comma_expression: expression ',' expression  */
#line 683 "parser.y"
                              { (yyval.sc_expr) = NewCommaOperator(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2579 "parser.c"
    break;

  case 125: /* comma_expression: comma_expression ',' expression  */
#line 685 "parser.y"
                              { (yyval.sc_expr) = NewCommaOperator(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2585 "parser.c"
    break;

  case 126: /* expression_list: expression  */
#line 689 "parser.y"
                              { (yyval.sc_expr) = ExpressionList(Cg->tokenLoc, NULL, (yyvsp[0].sc_expr)); }
#line 2591 "parser.c"
    break;

  case 127: /* expression_list: expression_list ',' expression  */
#line 691 "parser.y"
                              { (yyval.sc_expr) = ExpressionList(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2597 "parser.c"
    break;

  case 129: /* unary_expression: PLUSPLUS_SY unary_expression  */
#line 700 "parser.y"
                              { (yyval.sc_expr) = NewIncDecOperator(PREINC_OP, (yyvsp[0].sc_expr)); }
#line 2603 "parser.c"
    break;

  case 130: /* unary_expression: MINUSMINUS_SY unary_expression  */
#line 702 "parser.y"
                              { (yyval.sc_expr) = NewIncDecOperator(PREDEC_OP, (yyvsp[0].sc_expr)); }
#line 2609 "parser.c"
    break;

  case 131: /* unary_expression: '+' unary_expression  */
#line 704 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, POS_OP, '+', (yyvsp[0].sc_expr), 0); }
#line 2615 "parser.c"
    break;

  case 132: /* unary_expression: '-' unary_expression  */
#line 706 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, NEG_OP, '-', (yyvsp[0].sc_expr), 0); }
#line 2621 "parser.c"
    break;

  case 133: /* unary_expression: '!' unary_expression  */
#line 708 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, BNOT_OP, '!', (yyvsp[0].sc_expr), 0); }
#line 2627 "parser.c"
    break;

  case 134: /* unary_expression: '~' unary_expression  */
#line 710 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, NOT_OP, '~', (yyvsp[0].sc_expr), 1); }
#line 2633 "parser.c"
    break;

  case 136: /* cast_expression: '(' abstract_declaration ')' cast_expression  */
#line 722 "parser.y"
                              { (yyval.sc_expr) = NewCastOperator(Cg->tokenLoc, (yyvsp[0].sc_expr), GetTypePointer(&(yyvsp[-2].sc_decl)->loc, &(yyvsp[-2].sc_decl)->type)); }
#line 2639 "parser.c"
    break;

  case 138: /* multiplicative_expression: multiplicative_expression '*' cast_expression  */
#line 731 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, MUL_OP, '*', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2645 "parser.c"
    break;

  case 139: /* multiplicative_expression: multiplicative_expression '/' cast_expression  */
#line 733 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, DIV_OP, '/', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2651 "parser.c"
    break;

  case 140: /* multiplicative_expression: multiplicative_expression '%' cast_expression  */
#line 735 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, MOD_OP, '%', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2657 "parser.c"
    break;

  case 142: /* additive_expression: additive_expression '+' multiplicative_expression  */
#line 744 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, ADD_OP, '+', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2663 "parser.c"
    break;

  case 143: /* additive_expression: additive_expression '-' multiplicative_expression  */
#line 746 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, SUB_OP, '-', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2669 "parser.c"
    break;

  case 145: /* shift_expression: shift_expression LL_SY additive_expression  */
#line 755 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, SHL_OP, LL_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2675 "parser.c"
    break;

  case 146: /* shift_expression: shift_expression GG_SY additive_expression  */
#line 757 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, SHR_OP, GG_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2681 "parser.c"
    break;

  case 148: /* relational_expression: relational_expression '<' shift_expression  */
#line 766 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, LT_OP, '<', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2687 "parser.c"
    break;

  case 149: /* relational_expression: relational_expression '>' shift_expression  */
#line 768 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, GT_OP, '>', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2693 "parser.c"
    break;

  case 150: /* relational_expression: relational_expression LE_SY shift_expression  */
#line 770 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, LE_OP, LE_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2699 "parser.c"
    break;

  case 151: /* relational_expression: relational_expression GE_SY shift_expression  */
#line 772 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, GE_OP, GE_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2705 "parser.c"
    break;

  case 153: /* equality_expression: equality_expression EQ_SY relational_expression  */
#line 781 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, EQ_OP, EQ_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2711 "parser.c"
    break;

  case 154: /* equality_expression: equality_expression NE_SY relational_expression  */
#line 783 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, NE_OP, NE_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2717 "parser.c"
    break;

  case 156: /* AND_expression: AND_expression '&' equality_expression  */
#line 792 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, AND_OP, '&', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2723 "parser.c"
    break;

  case 158: /* exclusive_OR_expression: exclusive_OR_expression '^' AND_expression  */
#line 801 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, XOR_OP, '^', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2729 "parser.c"
    break;

  case 160: /* inclusive_OR_expression: inclusive_OR_expression '|' exclusive_OR_expression  */
#line 810 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, OR_OP, '|', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2735 "parser.c"
    break;

  case 162: /* logical_AND_expression: logical_AND_expression AND_SY inclusive_OR_expression  */
#line 819 "parser.y"
                              { (yyval.sc_expr) = NewBinaryBooleanOperator(Cg->tokenLoc, BAND_OP, AND_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2741 "parser.c"
    break;

  case 164: /* logical_OR_expression: logical_OR_expression OR_SY logical_AND_expression  */
#line 828 "parser.y"
                              { (yyval.sc_expr) = NewBinaryBooleanOperator(Cg->tokenLoc, BOR_OP, OR_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2747 "parser.c"
    break;

  case 166: /* conditional_expression: conditional_test '?' expression ':' conditional_expression  */
#line 837 "parser.y"
                              { (yyval.sc_expr) = NewConditionalOperator(Cg->tokenLoc, (yyvsp[-4].sc_expr), (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2753 "parser.c"
    break;

  case 167: /* conditional_test: logical_OR_expression  */
#line 841 "parser.y"
                              {  (yyval.sc_expr) = CheckBooleanExpr(Cg->tokenLoc, (yyvsp[0].sc_expr), 1); }
#line 2759 "parser.c"
    break;

  case 169: /* expression: postfix_expression '=' expression  */
#line 850 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGN_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2765 "parser.c"
    break;

  case 170: /* expression: postfix_expression ASSIGNMINUS_SY expression  */
#line 852 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNMINUS_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2771 "parser.c"
    break;

  case 171: /* expression: postfix_expression ASSIGNMOD_SY expression  */
#line 854 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNMOD_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2777 "parser.c"
    break;

  case 172: /* expression: postfix_expression ASSIGNPLUS_SY expression  */
#line 856 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNPLUS_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2783 "parser.c"
    break;

  case 173: /* expression: postfix_expression ASSIGNSLASH_SY expression  */
#line 858 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNSLASH_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2789 "parser.c"
    break;

  case 174: /* expression: postfix_expression ASSIGNSTAR_SY expression  */
#line 860 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNSTAR_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2795 "parser.c"
    break;

  case 175: /* function_definition: function_definition_header block_item_list '}'  */
#line 868 "parser.y"
                              { DefineFunction(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[-1].sc_stmt)); PopScope(); }
#line 2801 "parser.c"
    break;

  case 176: /* function_definition: function_definition_header '}'  */
#line 870 "parser.y"
                              { DefineFunction(Cg->tokenLoc, CurrentScope, (yyvsp[-1].sc_decl), NULL); PopScope(); }
#line 2807 "parser.c"
    break;

  case 177: /* function_definition_header: declaration_specifiers declarator '{'  */
#line 874 "parser.y"
                              { (yyval.sc_decl) = Function_Definition_Header(Cg->tokenLoc, (yyvsp[-1].sc_decl)); }
#line 2813 "parser.c"
    break;

  case 187: /* balanced_statement: statement_attribute balanced_statement  */
#line 893 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2819 "parser.c"
    break;

  case 190: /* dangling_statement: statement_attribute dangling_statement  */
#line 899 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2825 "parser.c"
    break;

  case 193: /* discard_statement: DISCARD_SY ';'  */
#line 912 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewDiscardStmt(Cg->tokenLoc, NULL); }
#line 2831 "parser.c"
    break;

  case 194: /* discard_statement: DISCARD_SY expression ';'  */
#line 914 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewDiscardStmt(Cg->tokenLoc, CheckBooleanExpr(Cg->tokenLoc, (yyvsp[-1].sc_expr), 1)); }
#line 2837 "parser.c"
    break;

  case 195: /* jump_statement: BREAK_SY ';'  */
#line 922 "parser.y"
                              { (yyval.sc_stmt) = NewJumpStmt(Cg->tokenLoc, BREAK_STMT); }
#line 2843 "parser.c"
    break;

  case 196: /* jump_statement: CONTINUE_SY ';'  */
#line 924 "parser.y"
                              { (yyval.sc_stmt) = NewJumpStmt(Cg->tokenLoc, CONTINUE_STMT); }
#line 2849 "parser.c"
    break;

  case 197: /* if_statement: if_header balanced_statement ELSE_SY balanced_statement  */
#line 932 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) SetThenElseStmts(Cg->tokenLoc, (yyvsp[-3].sc_stmt), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2855 "parser.c"
    break;

  case 198: /* dangling_if: if_header statement  */
#line 936 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) SetThenElseStmts(Cg->tokenLoc, (yyvsp[-1].sc_stmt), (yyvsp[0].sc_stmt), NULL); }
#line 2861 "parser.c"
    break;

  case 199: /* dangling_if: if_header balanced_statement ELSE_SY dangling_statement  */
#line 938 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) SetThenElseStmts(Cg->tokenLoc, (yyvsp[-3].sc_stmt), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2867 "parser.c"
    break;

  case 200: /* if_header: IF_SY '(' boolean_scalar_expression ')'  */
#line 942 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewIfStmt(Cg->tokenLoc, (yyvsp[-1].sc_expr), NULL, NULL); ; }
#line 2873 "parser.c"
    break;

  case 201: /* compound_statement: compound_header block_item_list compound_tail  */
#line 950 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewBlockStmt(Cg->tokenLoc, (yyvsp[-1].sc_stmt)); }
#line 2879 "parser.c"
    break;

  case 202: /* compound_statement: compound_header compound_tail  */
#line 952 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 2885 "parser.c"
    break;

  case 203: /* compound_header: '{'  */
#line 956 "parser.y"
                              { PushScope(NewScope()); CurrentScope->funindex = NextFunctionIndex; }
#line 2891 "parser.c"
    break;

  case 204: /* compound_tail: '}'  */
#line 960 "parser.y"
                              {
                                if (Cg->options.DumpParseTree)
                                    PrintScopeDeclarations();
                                PopScope();
                              }
#line 2901 "parser.c"
    break;

  case 206: /* block_item_list: block_item_list block_item  */
#line 969 "parser.y"
                              { (yyval.sc_stmt) = AddStmt((yyvsp[-1].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2907 "parser.c"
    break;

  case 208: /* block_item: statement  */
#line 974 "parser.y"
                              { (yyval.sc_stmt) = CheckStmt((yyvsp[0].sc_stmt)); }
#line 2913 "parser.c"
    break;

  case 209: /* expression_statement: for_expression ';'  */
#line 982 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[-1].sc_stmt) && (yyvsp[-1].sc_stmt)->exprst.next ? (stmt *) NewBlockStmt(Cg->tokenLoc, (yyvsp[-1].sc_stmt)) : (yyvsp[-1].sc_stmt); }
#line 2919 "parser.c"
    break;

  case 210: /* expression_statement: ';'  */
#line 984 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 2925 "parser.c"
    break;

  case 211: /* expression_statement2: expression  */
#line 988 "parser.y"
                              { (yyval.sc_stmt) = ExpressionStmt(Cg->tokenLoc, (yyvsp[0].sc_expr)); }
#line 2931 "parser.c"
    break;

  case 212: /* iteration_statement: WHILE_SY '(' boolean_scalar_expression ')' balanced_statement  */
#line 996 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, WHILE_STMT, NULL, (yyvsp[-2].sc_expr), NULL, (yyvsp[0].sc_stmt)); }
#line 2937 "parser.c"
    break;

  case 213: /* iteration_statement: DO_SY statement WHILE_SY '(' boolean_scalar_expression ')' ';'  */
#line 998 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, DO_STMT, NULL, (yyvsp[-2].sc_expr), NULL, (yyvsp[-5].sc_stmt)); }
#line 2943 "parser.c"
    break;

  case 214: /* iteration_statement: for_header for_init_opt ';' boolean_expression_opt ';' for_expression_opt ')' balanced_statement  */
#line 1000 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, FOR_STMT, (yyvsp[-6].sc_stmt), (yyvsp[-4].sc_expr), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); PopScope(); }
#line 2949 "parser.c"
    break;

  case 215: /* dangling_iteration: WHILE_SY '(' boolean_scalar_expression ')' dangling_statement  */
#line 1004 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, WHILE_STMT, NULL, (yyvsp[-2].sc_expr), NULL, (yyvsp[0].sc_stmt)); }
#line 2955 "parser.c"
    break;

  case 216: /* dangling_iteration: for_header for_init_opt ';' boolean_expression_opt ';' for_expression_opt ')' dangling_statement  */
#line 1006 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, FOR_STMT, (yyvsp[-6].sc_stmt), (yyvsp[-4].sc_expr), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); PopScope(); }
#line 2961 "parser.c"
    break;

  case 217: /* for_header: FOR_SY '('  */
#line 1011 "parser.y"
                              { PushScope(NewScope()); CurrentScope->funindex = NextFunctionIndex; (yyval.dummy) = 0; }
#line 2967 "parser.c"
    break;

  case 219: /* for_init_opt: declaration_specifiers init_declarator_list  */
#line 1016 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2973 "parser.c"
    break;

  case 220: /* boolean_scalar_expression: expression  */
#line 1021 "parser.y"
                              {  (yyval.sc_expr) = CheckBooleanExpr(Cg->tokenLoc, (yyvsp[0].sc_expr), 0); }
#line 2979 "parser.c"
    break;

  case 222: /* for_expression_opt: %empty  */
#line 1026 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 2985 "parser.c"
    break;

  case 224: /* for_expression: for_expression ',' expression_statement2  */
#line 1031 "parser.y"
                              {
                                stmt *lstmt = (yyvsp[-2].sc_stmt);
                                if (lstmt) {
                                    while (lstmt->exprst.next)
                                        lstmt = lstmt->exprst.next;
                                    lstmt->exprst.next = (yyvsp[0].sc_stmt);
                                    (yyval.sc_stmt) = (yyvsp[-2].sc_stmt);
                                } else {
                                    (yyval.sc_stmt) = (yyvsp[0].sc_stmt);
                                }
                              }
#line 3001 "parser.c"
    break;

  case 226: /* boolean_expression_opt: %empty  */
#line 1046 "parser.y"
                              { (yyval.sc_expr) = NULL; }
#line 3007 "parser.c"
    break;

  case 227: /* return_statement: RETURN_SY expression ';'  */
#line 1054 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewReturnStmt(Cg->tokenLoc, CurrentScope, (yyvsp[-1].sc_expr)); }
#line 3013 "parser.c"
    break;

  case 228: /* return_statement: RETURN_SY ';'  */
#line 1056 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewReturnStmt(Cg->tokenLoc, CurrentScope, NULL); }
#line 3019 "parser.c"
    break;

  case 236: /* constant: INTCONST_SY  */
#line 1083 "parser.y"
                              { (yyval.sc_expr) = (expr *) NewIConstNode(ICONST_OP, (yyvsp[0].sc_int), TYPE_BASE_CINT); }
#line 3025 "parser.c"
    break;

  case 237: /* constant: CFLOATCONST_SY  */
#line 1085 "parser.y"
                              { int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, ' ');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 3033 "parser.c"
    break;

  case 238: /* constant: FLOATCONST_SY  */
#line 1089 "parser.y"
                              { int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, 'f');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 3041 "parser.c"
    break;

  case 239: /* constant: FLOATHCONST_SY  */
#line 1093 "parser.y"
                              { int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, 'h');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 3049 "parser.c"
    break;

  case 240: /* constant: FLOATXCONST_SY  */
#line 1097 "parser.y"
                              {int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, 'x');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 3057 "parser.c"
    break;


#line 3061 "parser.c"

      default: break;
    }
  /* User semantic actions sometimes alter yychar, and that requires
     that yytoken be updated with the new translation.  We take the
     approach of translating immediately before every use of yytoken.
     One alternative is translating here after every semantic action,
     but that translation would be missed if the semantic action invokes
     YYABORT, YYACCEPT, or YYERROR immediately after altering yychar or
     if it invokes YYBACKUP.  In the case of YYABORT or YYACCEPT, an
     incorrect destructor might then be invoked immediately.  In the
     case of YYERROR or YYBACKUP, subsequent parser actions might lead
     to an incorrect destructor call or verbose syntax error message
     before the lookahead is translated.  */
  YY_SYMBOL_PRINT ("-> $$ =", YY_CAST (yysymbol_kind_t, yyr1[yyn]), &yyval, &yyloc);

  YYPOPSTACK (yylen);
  yylen = 0;

  *++yyvsp = yyval;

  /* Now 'shift' the result of the reduction.  Determine what state
     that goes to, based on the state we popped back to and the rule
     number reduced by.  */
  {
    const int yylhs = yyr1[yyn] - YYNTOKENS;
    const int yyi = yypgoto[yylhs] + *yyssp;
    yystate = (0 <= yyi && yyi <= YYLAST && yycheck[yyi] == *yyssp
               ? yytable[yyi]
               : yydefgoto[yylhs]);
  }

  goto yynewstate;


/*--------------------------------------.
| yyerrlab -- here on detecting error.  |
`--------------------------------------*/
yyerrlab:
  /* Make sure we have latest lookahead translation.  See comments at
     user semantic actions for why this is necessary.  */
  yytoken = yychar == YYEMPTY ? YYSYMBOL_YYEMPTY : YYTRANSLATE (yychar);
  /* If not already recovering from an error, report this error.  */
  if (!yyerrstatus)
    {
      ++yynerrs;
      yyerror (YY_("syntax error"));
    }

  if (yyerrstatus == 3)
    {
      /* If just tried and failed to reuse lookahead token after an
         error, discard it.  */

      if (yychar <= YYEOF)
        {
          /* Return failure if at end of input.  */
          if (yychar == YYEOF)
            YYABORT;
        }
      else
        {
          yydestruct ("Error: discarding",
                      yytoken, &yylval);
          yychar = YYEMPTY;
        }
    }

  /* Else will try to reuse lookahead token after shifting the error
     token.  */
  goto yyerrlab1;


/*---------------------------------------------------.
| yyerrorlab -- error raised explicitly by YYERROR.  |
`---------------------------------------------------*/
yyerrorlab:
  /* Pacify compilers when the user code never invokes YYERROR and the
     label yyerrorlab therefore never appears in user code.  */
  if (0)
    YYERROR;
  ++yynerrs;

  /* Do not reclaim the symbols of the rule whose action triggered
     this YYERROR.  */
  YYPOPSTACK (yylen);
  yylen = 0;
  YY_STACK_PRINT (yyss, yyssp);
  yystate = *yyssp;
  goto yyerrlab1;


/*-------------------------------------------------------------.
| yyerrlab1 -- common code for both syntax error and YYERROR.  |
`-------------------------------------------------------------*/
yyerrlab1:
  yyerrstatus = 3;      /* Each real token shifted decrements this.  */

  /* Pop stack until we find a state that shifts the error token.  */
  for (;;)
    {
      yyn = yypact[yystate];
      if (!yypact_value_is_default (yyn))
        {
          yyn += YYSYMBOL_YYerror;
          if (0 <= yyn && yyn <= YYLAST && yycheck[yyn] == YYSYMBOL_YYerror)
            {
              yyn = yytable[yyn];
              if (0 < yyn)
                break;
            }
        }

      /* Pop the current state because it cannot handle the error token.  */
      if (yyssp == yyss)
        YYABORT;


      yydestruct ("Error: popping",
                  YY_ACCESSING_SYMBOL (yystate), yyvsp);
      YYPOPSTACK (1);
      yystate = *yyssp;
      YY_STACK_PRINT (yyss, yyssp);
    }

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END


  /* Shift the error token.  */
  YY_SYMBOL_PRINT ("Shifting", YY_ACCESSING_SYMBOL (yyn), yyvsp, yylsp);

  yystate = yyn;
  goto yynewstate;


/*-------------------------------------.
| yyacceptlab -- YYACCEPT comes here.  |
`-------------------------------------*/
yyacceptlab:
  yyresult = 0;
  goto yyreturnlab;


/*-----------------------------------.
| yyabortlab -- YYABORT comes here.  |
`-----------------------------------*/
yyabortlab:
  yyresult = 1;
  goto yyreturnlab;


/*-----------------------------------------------------------.
| yyexhaustedlab -- YYNOMEM (memory exhaustion) comes here.  |
`-----------------------------------------------------------*/
yyexhaustedlab:
  yyerror (YY_("memory exhausted"));
  yyresult = 2;
  goto yyreturnlab;


/*----------------------------------------------------------.
| yyreturnlab -- parsing is finished, clean up and return.  |
`----------------------------------------------------------*/
yyreturnlab:
  if (yychar != YYEMPTY)
    {
      /* Make sure we have latest lookahead translation.  See comments at
         user semantic actions for why this is necessary.  */
      yytoken = YYTRANSLATE (yychar);
      yydestruct ("Cleanup: discarding lookahead",
                  yytoken, &yylval);
    }
  /* Do not reclaim the symbols of the rule whose action triggered
     this YYABORT or YYACCEPT.  */
  YYPOPSTACK (yylen);
  YY_STACK_PRINT (yyss, yyssp);
  while (yyssp != yyss)
    {
      yydestruct ("Cleanup: popping",
                  YY_ACCESSING_SYMBOL (+*yyssp), yyvsp);
      YYPOPSTACK (1);
    }
#ifndef yyoverflow
  if (yyss != yyssa)
    YYSTACK_FREE (yyss);
#endif

  return yyresult;
}

#line 1113 "parser.y"


