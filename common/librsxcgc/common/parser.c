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
  YYSYMBOL_ASSIGNAND_SY = 10,              /* ASSIGNAND_SY  */
  YYSYMBOL_ASSIGNOR_SY = 11,               /* ASSIGNOR_SY  */
  YYSYMBOL_ASSIGNXOR_SY = 12,              /* ASSIGNXOR_SY  */
  YYSYMBOL_ASSIGNSHL_SY = 13,              /* ASSIGNSHL_SY  */
  YYSYMBOL_ASSIGNSHR_SY = 14,              /* ASSIGNSHR_SY  */
  YYSYMBOL_BOOLEAN_SY = 15,                /* BOOLEAN_SY  */
  YYSYMBOL_BREAK_SY = 16,                  /* BREAK_SY  */
  YYSYMBOL_CASE_SY = 17,                   /* CASE_SY  */
  YYSYMBOL_CFLOATCONST_SY = 18,            /* CFLOATCONST_SY  */
  YYSYMBOL_COLONCOLON_SY = 19,             /* COLONCOLON_SY  */
  YYSYMBOL_CONST_SY = 20,                  /* CONST_SY  */
  YYSYMBOL_CONTINUE_SY = 21,               /* CONTINUE_SY  */
  YYSYMBOL_DEFAULT_SY = 22,                /* DEFAULT_SY  */
  YYSYMBOL_DISCARD_SY = 23,                /* DISCARD_SY  */
  YYSYMBOL_DO_SY = 24,                     /* DO_SY  */
  YYSYMBOL_EQ_SY = 25,                     /* EQ_SY  */
  YYSYMBOL_ELSE_SY = 26,                   /* ELSE_SY  */
  YYSYMBOL_ERROR_SY = 27,                  /* ERROR_SY  */
  YYSYMBOL_EXTERN_SY = 28,                 /* EXTERN_SY  */
  YYSYMBOL_FLOAT_SY = 29,                  /* FLOAT_SY  */
  YYSYMBOL_FLOATCONST_SY = 30,             /* FLOATCONST_SY  */
  YYSYMBOL_FLOATHCONST_SY = 31,            /* FLOATHCONST_SY  */
  YYSYMBOL_FLOATXCONST_SY = 32,            /* FLOATXCONST_SY  */
  YYSYMBOL_FOR_SY = 33,                    /* FOR_SY  */
  YYSYMBOL_GE_SY = 34,                     /* GE_SY  */
  YYSYMBOL_GG_SY = 35,                     /* GG_SY  */
  YYSYMBOL_GOTO_SY = 36,                   /* GOTO_SY  */
  YYSYMBOL_IDENT_SY = 37,                  /* IDENT_SY  */
  YYSYMBOL_IF_SY = 38,                     /* IF_SY  */
  YYSYMBOL_IN_SY = 39,                     /* IN_SY  */
  YYSYMBOL_INLINE_SY = 40,                 /* INLINE_SY  */
  YYSYMBOL_INOUT_SY = 41,                  /* INOUT_SY  */
  YYSYMBOL_INT_SY = 42,                    /* INT_SY  */
  YYSYMBOL_INTCONST_SY = 43,               /* INTCONST_SY  */
  YYSYMBOL_INTERNAL_SY = 44,               /* INTERNAL_SY  */
  YYSYMBOL_LE_SY = 45,                     /* LE_SY  */
  YYSYMBOL_LL_SY = 46,                     /* LL_SY  */
  YYSYMBOL_MINUSMINUS_SY = 47,             /* MINUSMINUS_SY  */
  YYSYMBOL_NE_SY = 48,                     /* NE_SY  */
  YYSYMBOL_OR_SY = 49,                     /* OR_SY  */
  YYSYMBOL_OUT_SY = 50,                    /* OUT_SY  */
  YYSYMBOL_PACKED_SY = 51,                 /* PACKED_SY  */
  YYSYMBOL_PLUSPLUS_SY = 52,               /* PLUSPLUS_SY  */
  YYSYMBOL_REGISTER_SY = 53,               /* REGISTER_SY  */
  YYSYMBOL_RETURN_SY = 54,                 /* RETURN_SY  */
  YYSYMBOL_ROW_MAJOR_SY = 55,              /* ROW_MAJOR_SY  */
  YYSYMBOL_SAMPLER_STATE_SY = 56,          /* SAMPLER_STATE_SY  */
  YYSYMBOL_COLUMN_MAJOR_SY = 57,           /* COLUMN_MAJOR_SY  */
  YYSYMBOL_STATIC_SY = 58,                 /* STATIC_SY  */
  YYSYMBOL_STRCONST_SY = 59,               /* STRCONST_SY  */
  YYSYMBOL_STRUCT_SY = 60,                 /* STRUCT_SY  */
  YYSYMBOL_SWITCH_SY = 61,                 /* SWITCH_SY  */
  YYSYMBOL_TEXOBJ_SY = 62,                 /* TEXOBJ_SY  */
  YYSYMBOL_INTERFACE_SY = 63,              /* INTERFACE_SY  */
  YYSYMBOL_THIS_SY = 64,                   /* THIS_SY  */
  YYSYMBOL_TYPEDEF_SY = 65,                /* TYPEDEF_SY  */
  YYSYMBOL_TYPEIDENT_SY = 66,              /* TYPEIDENT_SY  */
  YYSYMBOL_UNIFORM_SY = 67,                /* UNIFORM_SY  */
  YYSYMBOL_UNSIGNED_SY = 68,               /* UNSIGNED_SY  */
  YYSYMBOL_VARYING_SY = 69,                /* VARYING_SY  */
  YYSYMBOL_VOID_SY = 70,                   /* VOID_SY  */
  YYSYMBOL_WHILE_SY = 71,                  /* WHILE_SY  */
  YYSYMBOL_FIRST_USER_TOKEN_SY = 72,       /* FIRST_USER_TOKEN_SY  */
  YYSYMBOL_73_ = 73,                       /* ';'  */
  YYSYMBOL_74_ = 74,                       /* ','  */
  YYSYMBOL_75_ = 75,                       /* '='  */
  YYSYMBOL_76_ = 76,                       /* '{'  */
  YYSYMBOL_77_ = 77,                       /* '}'  */
  YYSYMBOL_78_ = 78,                       /* ':'  */
  YYSYMBOL_79_ = 79,                       /* '<'  */
  YYSYMBOL_80_ = 80,                       /* '>'  */
  YYSYMBOL_81_ = 81,                       /* '('  */
  YYSYMBOL_82_ = 82,                       /* ')'  */
  YYSYMBOL_83_ = 83,                       /* '['  */
  YYSYMBOL_84_ = 84,                       /* ']'  */
  YYSYMBOL_85_ = 85,                       /* '.'  */
  YYSYMBOL_86_ = 86,                       /* '+'  */
  YYSYMBOL_87_ = 87,                       /* '-'  */
  YYSYMBOL_88_ = 88,                       /* '!'  */
  YYSYMBOL_89_ = 89,                       /* '~'  */
  YYSYMBOL_90_ = 90,                       /* '*'  */
  YYSYMBOL_91_ = 91,                       /* '/'  */
  YYSYMBOL_92_ = 92,                       /* '%'  */
  YYSYMBOL_93_ = 93,                       /* '&'  */
  YYSYMBOL_94_ = 94,                       /* '^'  */
  YYSYMBOL_95_ = 95,                       /* '|'  */
  YYSYMBOL_96_ = 96,                       /* '?'  */
  YYSYMBOL_YYACCEPT = 97,                  /* $accept  */
  YYSYMBOL_compilation_unit = 98,          /* compilation_unit  */
  YYSYMBOL_external_declaration = 99,      /* external_declaration  */
  YYSYMBOL_declaration = 100,              /* declaration  */
  YYSYMBOL_abstract_declaration = 101,     /* abstract_declaration  */
  YYSYMBOL_declaration_specifiers = 102,   /* declaration_specifiers  */
  YYSYMBOL_abstract_declaration_specifiers = 103, /* abstract_declaration_specifiers  */
  YYSYMBOL_abstract_declaration_specifiers2 = 104, /* abstract_declaration_specifiers2  */
  YYSYMBOL_init_declarator_list = 105,     /* init_declarator_list  */
  YYSYMBOL_init_declarator = 106,          /* init_declarator  */
  YYSYMBOL_sampler_state_list = 107,       /* sampler_state_list  */
  YYSYMBOL_type_specifier = 108,           /* type_specifier  */
  YYSYMBOL_type_qualifier = 109,           /* type_qualifier  */
  YYSYMBOL_type_domain = 110,              /* type_domain  */
  YYSYMBOL_storage_class = 111,            /* storage_class  */
  YYSYMBOL_function_specifier = 112,       /* function_specifier  */
  YYSYMBOL_in_out = 113,                   /* in_out  */
  YYSYMBOL_struct_or_connector_specifier = 114, /* struct_or_connector_specifier  */
  YYSYMBOL_struct_compound_header = 115,   /* struct_compound_header  */
  YYSYMBOL_struct_or_connector_header = 116, /* struct_or_connector_header  */
  YYSYMBOL_struct_identifier = 117,        /* struct_identifier  */
  YYSYMBOL_untagged_struct_header = 118,   /* untagged_struct_header  */
  YYSYMBOL_struct_declaration_list = 119,  /* struct_declaration_list  */
  YYSYMBOL_struct_declaration = 120,       /* struct_declaration  */
  YYSYMBOL_annotation = 121,               /* annotation  */
  YYSYMBOL_122_1 = 122,                    /* $@1  */
  YYSYMBOL_annotation_decl_list = 123,     /* annotation_decl_list  */
  YYSYMBOL_annotation_string = 124,        /* annotation_string  */
  YYSYMBOL_declarator = 125,               /* declarator  */
  YYSYMBOL_semantic_declarator = 126,      /* semantic_declarator  */
  YYSYMBOL_basic_declarator = 127,         /* basic_declarator  */
  YYSYMBOL_array_size = 128,               /* array_size  */
  YYSYMBOL_function_decl_header = 129,     /* function_decl_header  */
  YYSYMBOL_abstract_declarator = 130,      /* abstract_declarator  */
  YYSYMBOL_parameter_list = 131,           /* parameter_list  */
  YYSYMBOL_parameter_declaration = 132,    /* parameter_declaration  */
  YYSYMBOL_abstract_parameter_list = 133,  /* abstract_parameter_list  */
  YYSYMBOL_non_empty_abstract_parameter_list = 134, /* non_empty_abstract_parameter_list  */
  YYSYMBOL_initializer = 135,              /* initializer  */
  YYSYMBOL_initializer_list = 136,         /* initializer_list  */
  YYSYMBOL_variable = 137,                 /* variable  */
  YYSYMBOL_basic_variable = 138,           /* basic_variable  */
  YYSYMBOL_primary_expression = 139,       /* primary_expression  */
  YYSYMBOL_postfix_expression = 140,       /* postfix_expression  */
  YYSYMBOL_actual_argument_list = 141,     /* actual_argument_list  */
  YYSYMBOL_non_empty_argument_list = 142,  /* non_empty_argument_list  */
  YYSYMBOL_comma_expression = 143,         /* comma_expression  */
  YYSYMBOL_expression_list = 144,          /* expression_list  */
  YYSYMBOL_unary_expression = 145,         /* unary_expression  */
  YYSYMBOL_cast_expression = 146,          /* cast_expression  */
  YYSYMBOL_multiplicative_expression = 147, /* multiplicative_expression  */
  YYSYMBOL_additive_expression = 148,      /* additive_expression  */
  YYSYMBOL_shift_expression = 149,         /* shift_expression  */
  YYSYMBOL_relational_expression = 150,    /* relational_expression  */
  YYSYMBOL_equality_expression = 151,      /* equality_expression  */
  YYSYMBOL_AND_expression = 152,           /* AND_expression  */
  YYSYMBOL_exclusive_OR_expression = 153,  /* exclusive_OR_expression  */
  YYSYMBOL_inclusive_OR_expression = 154,  /* inclusive_OR_expression  */
  YYSYMBOL_logical_AND_expression = 155,   /* logical_AND_expression  */
  YYSYMBOL_logical_OR_expression = 156,    /* logical_OR_expression  */
  YYSYMBOL_conditional_expression = 157,   /* conditional_expression  */
  YYSYMBOL_conditional_test = 158,         /* conditional_test  */
  YYSYMBOL_expression = 159,               /* expression  */
  YYSYMBOL_function_definition = 160,      /* function_definition  */
  YYSYMBOL_function_definition_header = 161, /* function_definition_header  */
  YYSYMBOL_statement = 162,                /* statement  */
  YYSYMBOL_balanced_statement = 163,       /* balanced_statement  */
  YYSYMBOL_dangling_statement = 164,       /* dangling_statement  */
  YYSYMBOL_statement_attribute = 165,      /* statement_attribute  */
  YYSYMBOL_discard_statement = 166,        /* discard_statement  */
  YYSYMBOL_jump_statement = 167,           /* jump_statement  */
  YYSYMBOL_if_statement = 168,             /* if_statement  */
  YYSYMBOL_dangling_if = 169,              /* dangling_if  */
  YYSYMBOL_if_header = 170,                /* if_header  */
  YYSYMBOL_compound_statement = 171,       /* compound_statement  */
  YYSYMBOL_compound_header = 172,          /* compound_header  */
  YYSYMBOL_compound_tail = 173,            /* compound_tail  */
  YYSYMBOL_block_item_list = 174,          /* block_item_list  */
  YYSYMBOL_block_item = 175,               /* block_item  */
  YYSYMBOL_expression_statement = 176,     /* expression_statement  */
  YYSYMBOL_expression_statement2 = 177,    /* expression_statement2  */
  YYSYMBOL_iteration_statement = 178,      /* iteration_statement  */
  YYSYMBOL_dangling_iteration = 179,       /* dangling_iteration  */
  YYSYMBOL_for_header = 180,               /* for_header  */
  YYSYMBOL_for_init_opt = 181,             /* for_init_opt  */
  YYSYMBOL_boolean_scalar_expression = 182, /* boolean_scalar_expression  */
  YYSYMBOL_for_expression_opt = 183,       /* for_expression_opt  */
  YYSYMBOL_for_expression = 184,           /* for_expression  */
  YYSYMBOL_boolean_expression_opt = 185,   /* boolean_expression_opt  */
  YYSYMBOL_return_statement = 186,         /* return_statement  */
  YYSYMBOL_member_identifier = 187,        /* member_identifier  */
  YYSYMBOL_scope_identifier = 188,         /* scope_identifier  */
  YYSYMBOL_semantics_identifier = 189,     /* semantics_identifier  */
  YYSYMBOL_semantics_name = 190,           /* semantics_name  */
  YYSYMBOL_type_identifier = 191,          /* type_identifier  */
  YYSYMBOL_variable_identifier = 192,      /* variable_identifier  */
  YYSYMBOL_identifier = 193,               /* identifier  */
  YYSYMBOL_constant = 194                  /* constant  */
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
#define YYFINAL  55
/* YYLAST -- Last index in YYTABLE.  */
#define YYLAST   2170

/* YYNTOKENS -- Number of terminals.  */
#define YYNTOKENS  97
/* YYNNTS -- Number of nonterminals.  */
#define YYNNTS  98
/* YYNRULES -- Number of rules.  */
#define YYNRULES  255
/* YYNSTATES -- Number of states.  */
#define YYNSTATES  419

/* YYMAXUTOK -- Last valid token kind.  */
#define YYMAXUTOK   327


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
       2,     2,     2,    88,     2,     2,     2,    92,    93,     2,
      81,    82,    90,    86,    74,    87,    85,    91,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,    78,    73,
      79,    75,    80,    96,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,    83,     2,    84,    94,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,    76,    95,    77,    89,     2,     2,     2,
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
      65,    66,    67,    68,    69,    70,    71,    72
};

#if YYDEBUG
/* YYRLINE[YYN] -- Source line where rule number YYN was defined.  */
static const yytype_int16 yyrline[] =
{
       0,   262,   262,   263,   270,   272,   273,   277,   279,   281,
     285,   292,   294,   299,   301,   303,   305,   307,   309,   311,
     316,   318,   320,   322,   324,   326,   328,   332,   334,   338,
     340,   342,   344,   346,   350,   351,   358,   360,   362,   368,
     370,   372,   374,   376,   378,   380,   392,   394,   396,   404,
     406,   414,   416,   424,   426,   434,   436,   438,   447,   449,
     451,   455,   465,   467,   469,   471,   475,   476,   479,   483,
     484,   487,   489,   508,   508,   513,   514,   515,   519,   520,
     527,   529,   533,   535,   537,   541,   543,   545,   547,   549,
     551,   553,   557,   561,   566,   567,   569,   586,   588,   592,
     594,   599,   600,   603,   609,   622,   624,   626,   630,   632,
     644,   646,   648,   652,   660,   661,   662,   664,   666,   668,
     670,   678,   679,   681,   683,   685,   687,   692,   693,   696,
     698,   703,   705,   709,   711,   719,   720,   722,   724,   726,
     728,   730,   738,   742,   750,   751,   753,   755,   763,   764,
     766,   774,   775,   777,   785,   786,   788,   790,   792,   800,
     801,   803,   811,   812,   820,   821,   829,   830,   838,   839,
     847,   848,   856,   857,   861,   869,   870,   872,   874,   876,
     878,   880,   882,   884,   886,   888,   890,   898,   900,   904,
     912,   913,   916,   917,   918,   919,   920,   921,   922,   923,
     927,   928,   929,   934,   935,   942,   944,   952,   954,   962,
     966,   968,   972,   980,   982,   986,   990,   998,   999,  1003,
    1004,  1012,  1014,  1018,  1026,  1028,  1030,  1034,  1036,  1041,
    1045,  1046,  1051,  1055,  1057,  1060,  1061,  1075,  1077,  1084,
    1086,  1094,  1095,  1098,  1101,  1104,  1105,  1107,  1111,  1114,
    1117,  1120,  1122,  1126,  1130,  1134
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
  "ASSIGNSTAR_SY", "ASSIGNAND_SY", "ASSIGNOR_SY", "ASSIGNXOR_SY",
  "ASSIGNSHL_SY", "ASSIGNSHR_SY", "BOOLEAN_SY", "BREAK_SY", "CASE_SY",
  "CFLOATCONST_SY", "COLONCOLON_SY", "CONST_SY", "CONTINUE_SY",
  "DEFAULT_SY", "DISCARD_SY", "DO_SY", "EQ_SY", "ELSE_SY", "ERROR_SY",
  "EXTERN_SY", "FLOAT_SY", "FLOATCONST_SY", "FLOATHCONST_SY",
  "FLOATXCONST_SY", "FOR_SY", "GE_SY", "GG_SY", "GOTO_SY", "IDENT_SY",
  "IF_SY", "IN_SY", "INLINE_SY", "INOUT_SY", "INT_SY", "INTCONST_SY",
  "INTERNAL_SY", "LE_SY", "LL_SY", "MINUSMINUS_SY", "NE_SY", "OR_SY",
  "OUT_SY", "PACKED_SY", "PLUSPLUS_SY", "REGISTER_SY", "RETURN_SY",
  "ROW_MAJOR_SY", "SAMPLER_STATE_SY", "COLUMN_MAJOR_SY", "STATIC_SY",
  "STRCONST_SY", "STRUCT_SY", "SWITCH_SY", "TEXOBJ_SY", "INTERFACE_SY",
  "THIS_SY", "TYPEDEF_SY", "TYPEIDENT_SY", "UNIFORM_SY", "UNSIGNED_SY",
  "VARYING_SY", "VOID_SY", "WHILE_SY", "FIRST_USER_TOKEN_SY", "';'", "','",
  "'='", "'{'", "'}'", "':'", "'<'", "'>'", "'('", "')'", "'['", "']'",
  "'.'", "'+'", "'-'", "'!'", "'~'", "'*'", "'/'", "'%'", "'&'", "'^'",
  "'|'", "'?'", "$accept", "compilation_unit", "external_declaration",
  "declaration", "abstract_declaration", "declaration_specifiers",
  "abstract_declaration_specifiers", "abstract_declaration_specifiers2",
  "init_declarator_list", "init_declarator", "sampler_state_list",
  "type_specifier", "type_qualifier", "type_domain", "storage_class",
  "function_specifier", "in_out", "struct_or_connector_specifier",
  "struct_compound_header", "struct_or_connector_header",
  "struct_identifier", "untagged_struct_header", "struct_declaration_list",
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
  "scope_identifier", "semantics_identifier", "semantics_name",
  "type_identifier", "variable_identifier", "identifier", "constant", YY_NULLPTR
};

static const char *
yysymbol_name (yysymbol_kind_t yysymbol)
{
  return yytname[yysymbol];
}
#endif

#define YYPACT_NINF (-342)

#define yypact_value_is_default(Yyn) \
  ((Yyn) == YYPACT_NINF)

#define YYTABLE_NINF (-249)

#define yytable_value_is_error(Yyn) \
  0

/* YYPACT[STATE-NUM] -- Index in YYTABLE of the portion describing
   STATE-NUM.  */
static const yytype_int16 yypact[] =
{
    1952,  -342,  -342,  -342,   -57,  -342,  -342,  -342,  -342,  -342,
    -342,  -342,  -342,  2100,  -342,  -342,  -342,    -8,  -342,    -8,
    2100,  -342,  -342,    31,  -342,  -342,  -342,  1892,  -342,  -342,
      10,  -342,    72,  -342,  2100,  2100,  2100,  2100,  2100,  -342,
     -50,   -50,  -342,   387,  -342,  -342,  -342,  -342,   -42,  -342,
    -342,  -342,  -342,  -342,  -342,  -342,  -342,    49,  -342,    75,
    -342,   124,    -5,   107,  1689,    70,  -342,  -342,  -342,  -342,
    -342,  -342,  -342,  -342,  -342,  -342,  -342,  -342,  -342,  2012,
    -342,  2012,    20,  -342,    66,    36,  1037,   769,  -342,  -342,
    -342,    57,    83,  -342,  1571,  1571,  1101,    89,  -342,  -342,
     694,    88,  1571,  1571,  1571,  1571,  -342,    10,    38,  -342,
    -342,  -342,   260,  -342,  -342,   128,   135,    53,    -1,    62,
      85,    37,   111,   211,   -25,  -342,   121,  -342,  -342,  -342,
    -342,   769,  -342,  -342,  -342,  -342,   769,  -342,   465,   542,
    -342,  -342,  -342,  -342,  -342,   619,   151,  -342,   204,  -342,
     209,  -342,    -8,  -342,     9,   845,  -342,  -342,  -342,   -15,
    -342,  1165,  -342,     9,    25,    32,  -342,   152,   158,    66,
    -342,  1777,  -342,  -342,  1821,  -342,  -342,  -342,  -342,  -342,
      38,   168,   177,  -342,  1635,  1635,    13,  -342,  -342,  -342,
     176,  1635,   169,  -342,    33,    44,    87,  -342,  -342,  -342,
    -342,   181,  1635,   -12,  1635,  1635,  1635,  1635,  1635,  1635,
    1635,  1635,  1635,  1635,  -342,  -342,  1635,  1229,  1635,    29,
    1635,  1635,  1635,  1635,  1635,  1635,  1635,  1635,  1635,  1635,
    1635,  1635,  1635,  1635,  1635,  1635,  1635,  1635,  1635,  -342,
    -342,  -342,   232,  -342,  -342,   465,  -342,  -342,     9,   186,
    -342,   187,  -342,  1635,    66,  -342,  -342,  -342,  -342,  -342,
     909,  -342,  -342,  -342,   179,  -342,   106,  -342,   180,  -342,
     188,   192,  2056,  -342,  -342,  2100,  -342,  -342,  -342,  -342,
    -342,   195,  -342,   196,  -342,   197,  1635,  1635,  -342,  1635,
    -342,   238,  -342,    50,  -342,   198,   202,  -342,  -342,  -342,
    -342,  -342,  -342,  -342,  -342,  -342,  -342,  -342,   203,   210,
    -342,   205,  -342,  -342,  -342,  -342,  -342,  -342,   128,   128,
     135,   135,    53,    53,    53,    53,    -1,    -1,    62,    85,
      37,   111,   211,   215,   769,  -342,   220,  1304,  -342,  -342,
    -342,  1368,   127,  -342,   138,  1733,    66,   252,    29,  -342,
    1368,  1432,  -342,  -342,  1635,  -342,   769,  -342,  -342,  -342,
     214,  1635,  -342,   216,  1368,  -342,  1635,  -342,  1635,  -342,
    -342,  -342,   225,     0,  -342,   973,  -342,  -342,  -342,    66,
     218,   217,  -342,  -342,  -342,   221,   222,  -342,  -342,   230,
    -342,  1368,    54,  -342,  -342,  1496,  -342,  -342,  -342,  -342,
     227,  -342,  -342,  -342,   233,  -342,    95,  1368,  -342,   234,
     250,   244,  -342,  -342,   769,  -342,  -342,  -342,  -342
};

/* YYDEFACT[STATE-NUM] -- Default reduction number in state STATE-NUM.
   Performed when YYTABLE does not specify something else to do.  Zero
   means the default is an error.  */
static const yytype_uint8 yydefact[] =
{
       0,    45,    41,    46,     0,    52,    39,    55,    53,    57,
      36,    54,    56,     0,    47,    48,    51,    68,    42,     0,
       0,   248,    49,     0,    50,    40,     6,     0,     2,     4,
       0,    11,    13,    20,     0,     0,     0,     0,     0,    43,
      60,     0,     5,     0,    44,     9,    19,   250,    62,    67,
      66,    65,    12,    37,    38,     1,     3,    86,     7,     0,
      27,    29,    80,    82,     0,     0,    85,    26,    21,    23,
      22,    25,    24,    14,    16,    15,    18,    17,   215,     0,
      61,     0,     0,   252,     0,     0,     0,     0,   253,   254,
     255,     0,     0,   251,     0,     0,     0,     0,   222,   188,
       0,     0,     0,     0,     0,     0,   219,     0,    20,   114,
     110,   121,   135,   142,   144,   148,   151,   154,   159,   162,
     164,   166,   168,   170,   172,   175,     0,   223,   220,   190,
     191,     0,   193,   194,   197,   200,     0,   192,     0,     0,
     217,   195,   235,   196,   201,     0,     0,   198,     0,   113,
     249,   115,     0,     8,     0,     0,   189,    73,    81,     0,
      93,     0,   103,     0,    94,     0,    97,     0,   102,     0,
      71,     0,    69,    72,     0,   207,   112,   249,   208,   205,
       0,     0,     0,   229,     0,     0,   135,   137,   136,   240,
       0,     0,     0,    94,     0,     0,     0,   138,   139,   140,
     141,    29,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,   123,   122,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,   199,
     202,   210,   190,   216,   214,     0,   187,   218,     0,     0,
     230,   233,   221,     0,     0,    63,    64,   244,    28,    31,
       0,    30,   105,    75,     0,   245,    83,    89,     0,    92,
      99,    10,     0,    90,    91,     0,    87,    58,    70,    59,
     206,     0,   232,     0,   239,     0,     0,     0,   117,     0,
     116,     0,   203,     0,   133,     0,     0,   177,   178,   179,
     180,   181,   182,   183,   184,   185,   186,   176,     0,   128,
     129,     0,   242,   124,   241,   145,   146,   147,   149,   150,
     153,   152,   158,   157,   155,   156,   160,   161,   163,   165,
     167,   169,   171,     0,     0,   213,   231,     0,   236,   111,
      34,     0,     0,   108,     0,     0,     0,     0,     0,    88,
       0,     0,    98,   104,     0,   212,     0,   143,   132,   131,
       0,     0,   118,     0,     0,   126,     0,   125,     0,   209,
     211,   237,     0,     0,    32,     0,   106,    74,    76,     0,
       0,     0,   246,   100,    96,     0,     0,   224,   227,     0,
     134,     0,     0,   130,   173,     0,    35,    33,   107,   109,
      78,    84,   247,    95,     0,   204,     0,     0,   119,     0,
       0,     0,   225,   120,     0,    79,    77,   226,   228
};

/* YYPGOTO[NTERM-NUM].  */
static const yytype_int16 yypgoto[] =
{
    -342,  -342,   291,     1,   -89,   -37,    17,  -342,    71,   166,
    -342,     5,   289,   290,   293,   294,   295,  -342,   282,  -342,
     311,  -342,   251,    42,  -342,  -342,  -342,  -342,   -18,  -342,
    -342,   -14,  -342,  -342,  -342,    61,  -342,  -342,  -145,  -341,
    -342,    80,  -342,   150,  -342,  -342,  -342,  -342,    79,  -201,
       3,    14,   -32,    11,   103,   104,   109,   112,   102,  -342,
    -158,  -342,   -51,    34,  -342,   -72,  -127,  -123,  -342,  -342,
    -342,  -342,  -342,  -342,  -342,   206,    97,   213,  -125,  -342,
      94,  -342,  -342,  -342,  -342,  -174,   -46,  -138,  -342,  -342,
       4,  -342,   194,  -342,    40,   270,   -17,  -342
};

/* YYDEFGOTO[NTERM-NUM].  */
static const yytype_int16 yydefgoto[] =
{
       0,    27,    28,   106,   162,    30,    31,    32,    59,    60,
     342,   180,    34,    35,    36,    37,    38,    39,    79,    40,
      48,    41,   171,   172,   158,   263,   345,   411,   201,    62,
      63,   268,    64,   271,   165,   166,   167,   168,   343,   344,
     109,   110,   111,   112,   308,   309,   194,   293,   113,   114,
     115,   116,   117,   118,   119,   120,   121,   122,   123,   124,
     125,   126,   127,   173,    43,   128,   129,   130,   131,   132,
     133,   134,   135,   136,   137,   138,   244,   139,   140,   141,
     142,   143,   144,   145,   249,   283,   250,   146,   372,   147,
     313,   148,   255,   266,    44,   149,   150,   151
};

/* YYTABLE[YYPACT[STATE-NUM]] -- What to do in state STATE-NUM.  If
   positive, shift that token.  If negative, reduce the rule whose
   number is the opposite.  If YYTABLE_NINF, syntax error.  */
static const yytype_int16 yytable[] =
{
      50,    29,    50,   269,   239,    33,   107,   251,   240,   242,
     261,   192,    61,    66,   247,   182,    45,   285,    33,   315,
     316,   317,    47,   392,   237,    33,    78,   163,    29,    47,
      46,   295,    33,   227,    42,   181,   152,    52,   264,    33,
      33,    33,    33,    33,   228,   190,    47,    47,   108,   195,
     406,    73,    74,    75,    76,    77,   396,    49,    21,    49,
     214,    42,   -11,    54,   241,   215,    47,   177,  -248,    33,
      65,  -174,   296,    53,   157,    57,    57,   397,   229,   230,
     170,   164,   170,    58,    33,   357,    33,   231,   225,   169,
      66,   -11,     3,   175,   217,   312,   218,    21,   219,   226,
       5,   107,   107,    47,   262,   108,   272,   287,   248,   178,
     232,     7,     8,     9,   273,   288,    11,   193,   289,   202,
     247,   203,    12,    67,   361,   196,   290,    14,   407,    15,
      16,   234,   362,   282,   195,   257,   408,    66,   183,    22,
     282,    24,   257,   108,   108,   270,    66,    65,   153,   154,
     108,   294,   276,   297,   298,   299,   300,   301,   302,   303,
     304,   305,   306,   371,   184,   307,   310,   311,   291,   407,
     191,   292,   170,   187,   188,   170,    33,   413,   233,    33,
     386,   197,   198,   199,   200,   159,   353,   333,   160,   347,
     161,   348,   256,   269,    65,   322,   323,   324,   325,   155,
     156,   373,   314,    65,   374,   383,   235,   369,   107,   262,
     394,   370,   375,   278,   236,   376,   278,   238,   220,   221,
     222,   223,   224,   254,   252,   253,   318,   319,  -243,   387,
     399,    66,   275,   388,   274,   163,   358,   177,   359,   320,
     321,   280,   326,   327,   186,   186,    80,    80,   281,   284,
     108,   286,   186,   186,   186,   186,   155,   251,   334,   337,
     346,   253,   399,   350,   349,   204,   205,   206,   207,   208,
     209,   210,   211,   212,   213,   351,   354,    33,   355,   356,
      33,   360,   363,   364,   366,   365,   282,   417,    65,   367,
     262,   418,   193,   368,   154,   381,   389,   391,   395,   262,
     401,   402,   410,   282,   404,   403,   412,   214,   107,   415,
     390,   186,   215,   262,   405,   393,   414,   416,    56,   336,
     258,    68,    69,    81,   262,    70,    71,    72,   379,   380,
      51,   314,   174,   352,   339,   216,   328,   385,   329,   332,
     262,   217,   335,   218,   330,   219,   378,   338,   331,   409,
      33,   245,   382,   265,   176,     0,   262,     0,     0,     0,
       0,     0,   400,     0,     0,     0,     0,     0,     0,     0,
     186,   186,   186,   186,   186,   186,   186,   186,   186,   186,
     186,   186,   186,   186,   186,   186,   186,   186,     1,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     2,    82,     0,    83,    84,     3,    85,     0,
      86,    87,     0,     0,     4,     5,     6,    88,    89,    90,
      91,     0,     0,     0,    47,    92,     7,     8,     9,    10,
      93,    11,     0,     0,    94,     0,   186,    12,    13,    95,
       0,    96,    14,     0,    15,    16,     0,    17,     0,    18,
      19,     0,    20,    21,    22,    23,    24,    25,    97,     0,
      98,     0,     0,    78,    99,     0,     1,     0,   100,     0,
     101,     0,     0,   102,   103,   104,   105,     0,     0,     0,
       2,    82,     0,    83,    84,     3,    85,     0,    86,    87,
       0,     0,     4,     5,     6,    88,    89,    90,    91,     0,
       0,   186,    47,    92,     7,     8,     9,    10,    93,    11,
       0,     0,    94,     0,     0,    12,    13,    95,   186,    96,
      14,     0,    15,    16,     0,    17,     0,    18,    19,     0,
      20,    21,    22,    23,    24,    25,    97,     0,    98,     0,
       0,    78,   243,     1,     0,     0,   100,     0,   101,     0,
       0,   102,   103,   104,   105,     0,     0,     2,    82,     0,
      83,    84,     3,    85,     0,    86,    87,     0,     0,     4,
       5,     6,    88,    89,    90,    91,     0,     0,     0,    47,
      92,     7,     8,     9,    10,    93,    11,     0,     0,    94,
       0,     0,    12,    13,    95,     0,    96,    14,     0,    15,
      16,     0,    17,     0,    18,    19,     0,    20,    21,    22,
      23,    24,    25,    97,     0,    98,     0,     0,    78,   246,
       1,     0,     0,   100,     0,   101,     0,     0,   102,   103,
     104,   105,     0,     0,     2,     0,     0,    83,    84,     3,
       0,     0,     0,     0,     0,     0,     0,     5,     6,    88,
      89,    90,     0,     0,     0,     0,    47,     0,     7,     8,
       9,    10,    93,    11,     0,     0,    94,     0,     0,    12,
      13,    95,     0,     0,    14,     0,    15,    16,     0,    17,
       0,    18,    19,     0,    20,    21,    22,    23,    24,    25,
       0,     0,  -234,     0,     0,     1,     0,     0,     0,     0,
     100,     0,     0,     0,     0,   102,   103,   104,   105,     2,
       0,     0,    83,    84,     3,     0,     0,     0,     0,     0,
       0,     0,     5,     6,    88,    89,    90,     0,     0,     0,
       0,    47,     0,     7,     8,     9,    10,    93,    11,     0,
       0,    94,     0,     0,    12,    13,    95,     0,     0,    14,
       0,    15,    16,     0,    17,     0,    18,    19,     0,     0,
      21,    22,    23,    24,    25,     0,     0,     0,     0,     0,
       1,     0,     0,     0,     0,   100,     0,     0,     0,     0,
     102,   103,   104,   105,     2,    82,     0,    83,    84,     0,
      85,     0,    86,    87,     0,     0,     0,     0,     6,    88,
      89,    90,    91,     0,     0,     0,    47,    92,     0,     0,
       0,    10,    93,     0,     0,     0,    94,     0,     0,     0,
       0,    95,     0,    96,     0,     0,     0,     0,     0,    17,
       0,    18,    19,     0,     0,    21,     0,    23,     0,    25,
      97,     0,    98,     0,     0,    78,     1,     0,     0,     0,
     100,     0,   101,     0,     0,   102,   103,   104,   105,     0,
       2,     0,     0,    83,    84,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     6,    88,    89,    90,     0,     0,
       0,     0,    47,     0,     0,     0,     0,    10,    93,     0,
       0,     0,    94,     0,     0,     0,     0,    95,     0,     0,
       0,   259,     0,     0,     0,    17,     0,    18,    19,     0,
       1,    21,     0,    23,     0,    25,     0,     0,     0,     0,
       0,   260,     0,     0,     2,     0,   100,    83,    84,     0,
       0,   102,   103,   104,   105,     0,     0,     0,     6,    88,
      89,    90,     0,     0,     0,     0,    47,     0,     0,     0,
       0,    10,    93,     0,     0,     0,    94,     0,     0,     0,
       0,    95,     0,     0,     0,   340,     0,     0,     0,    17,
       0,    18,    19,     0,     1,    21,     0,    23,     0,    25,
       0,     0,     0,     0,     0,   341,     0,     0,     2,     0,
     100,    83,    84,     0,     0,   102,   103,   104,   105,     0,
       0,     0,     6,    88,    89,    90,     0,     0,     0,     0,
      47,     0,     0,     0,     0,    10,    93,     0,     0,     0,
      94,     0,     0,     0,     0,    95,     0,     0,     0,     0,
       0,     0,     0,    17,     0,    18,    19,     0,     1,    21,
       0,    23,     0,    25,     0,     0,     0,     0,     0,   341,
     398,     0,     2,     0,   100,    83,    84,     0,     0,   102,
     103,   104,   105,     0,     0,     0,     6,    88,    89,    90,
       0,     0,     0,     0,    47,     0,     0,     0,     0,    10,
      93,     0,     0,     0,    94,     0,     0,     0,     0,    95,
       0,     0,     0,     0,     0,     0,     0,    17,     0,    18,
      19,     0,     1,    21,     0,    23,     0,    25,     0,     0,
     179,     0,     0,     0,     0,     0,     2,     0,   100,    83,
      84,     0,     0,   102,   103,   104,   105,     0,     0,     0,
       6,    88,    89,    90,     0,     0,     0,     0,    47,     0,
       0,     0,     0,    10,    93,     0,     0,     0,    94,     0,
       0,     0,     0,    95,     0,     0,     0,     0,     0,     0,
       0,    17,     0,    18,    19,     0,     1,    21,     0,    23,
       0,    25,     0,     0,   189,     0,     0,     0,     0,     0,
       2,     0,   100,    83,    84,     0,     0,   102,   103,   104,
     105,     0,     0,     0,     6,    88,    89,    90,     0,     0,
       0,     0,    47,     0,     0,     0,     0,    10,    93,     0,
       0,     0,    94,     0,     0,     0,     0,    95,     0,     0,
       0,     0,     0,     0,     0,    17,     0,    18,    19,     0,
       1,    21,     0,    23,     0,    25,     0,     0,     0,     0,
       0,     0,     0,     0,     2,     0,   100,    83,    84,   267,
       0,   102,   103,   104,   105,     0,     0,     0,     6,    88,
      89,    90,     0,     0,     0,     0,    47,     0,     0,     0,
       0,    10,    93,     0,     0,     0,    94,     0,     0,     0,
       0,    95,     0,     0,     0,     0,     0,     0,     0,    17,
       0,    18,    19,     0,     0,    21,     0,    23,     0,    25,
       0,     0,     0,     0,     0,     1,     0,     0,     0,     0,
     100,  -127,     0,     0,     0,   102,   103,   104,   105,     2,
       0,     0,    83,    84,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     6,    88,    89,    90,     0,     0,     0,
       0,    47,     0,     0,     0,     0,    10,    93,     0,     0,
       0,    94,     0,     0,     0,     0,    95,     0,     0,     0,
       0,     0,     0,     0,    17,     0,    18,    19,     0,     1,
      21,     0,    23,     0,    25,     0,     0,  -238,     0,     0,
       0,     0,     0,     2,     0,   100,    83,    84,     0,     0,
     102,   103,   104,   105,     0,     0,     0,     6,    88,    89,
      90,     0,     0,     0,     0,    47,     0,     0,     0,     0,
      10,    93,     0,     0,     0,    94,     0,     0,     0,     0,
      95,     0,     0,     0,     0,     0,     0,     0,    17,     0,
      18,    19,     0,     1,    21,     0,    23,     0,    25,     0,
       0,     0,     0,     0,   341,     0,     0,     2,     0,   100,
      83,    84,     0,     0,   102,   103,   104,   105,     0,     0,
       0,     6,    88,    89,    90,     0,     0,     0,     0,    47,
       0,     0,     0,     0,    10,    93,     0,     0,     0,    94,
       0,     0,     0,     0,    95,     0,     0,     0,     0,     0,
       0,     0,    17,     0,    18,    19,     0,     1,    21,     0,
      23,     0,    25,     0,     0,     0,     0,     0,     0,     0,
       0,     2,     0,   100,    83,    84,   384,     0,   102,   103,
     104,   105,     0,     0,     0,     6,    88,    89,    90,     0,
       0,     0,     0,    47,     0,     0,     0,     0,    10,    93,
       0,     0,     0,    94,     0,     0,     0,     0,    95,     0,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     0,    23,     0,    25,     0,     0,     0,
       0,     0,     1,     0,     0,     0,     0,   100,  -234,     0,
       0,     0,   102,   103,   104,   105,     2,     0,     0,    83,
      84,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       6,    88,    89,    90,     0,     0,     0,     0,    47,     0,
       0,     0,     0,    10,    93,     0,     0,     0,    94,     0,
       0,     0,     0,    95,     0,     0,     0,     0,     0,     0,
       0,    17,     0,    18,    19,     0,     1,    21,     0,    23,
       0,    25,     0,     0,     0,     0,     0,     0,     0,     0,
       2,     0,   185,    83,    84,     0,     0,   102,   103,   104,
     105,     0,     0,     0,     6,    88,    89,    90,     0,     0,
       0,     0,    47,     0,     0,     0,     0,    10,    93,     0,
       0,     0,    94,     0,     0,     0,     0,    95,     0,     0,
       1,     0,     0,     0,     0,    17,     0,    18,    19,     0,
       0,    21,     0,    23,     2,    25,     0,     0,     0,     3,
       0,     0,     0,     0,     0,     0,   100,     5,     6,     0,
       0,   102,   103,   104,   105,     0,     0,     0,     7,     8,
       9,    10,     0,    11,     1,     0,     0,     0,     0,    12,
      13,     0,     0,     0,    14,     0,    15,    16,     2,    17,
       0,    18,    19,     3,    20,    21,    22,    23,    24,    25,
       4,     5,     6,     0,     0,     0,     0,     0,     0,     0,
      47,  -101,     7,     8,     9,    10,     0,    11,     1,     0,
       0,     0,     0,    12,    13,     0,     0,     0,    14,     0,
      15,    16,     2,    17,     0,    18,    19,     3,    20,    21,
      22,    23,    24,    25,     4,     5,     6,     0,     0,     0,
       0,     0,     0,   377,     0,     0,     7,     8,     9,    10,
       0,    11,     1,     0,     0,     0,     0,    12,    13,     0,
       0,     0,    14,     0,    15,    16,     2,    17,     0,    18,
      19,     3,    20,    21,    22,    23,    24,    25,     4,     5,
       6,     0,     0,     0,   277,     0,     0,     0,     0,     0,
       7,     8,     9,    10,     0,    11,     0,     0,     0,     0,
       0,    12,    13,     0,     0,     0,    14,     0,    15,    16,
       0,    17,     0,    18,    19,     0,    20,    21,    22,    23,
      24,    25,    55,     1,     0,     0,     0,     0,   279,     0,
       0,     0,     0,     0,     0,     0,     0,     2,     0,     0,
       0,     0,     3,     0,     0,     0,     0,     0,     0,     4,
       5,     6,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     7,     8,     9,    10,     0,    11,     0,     0,     0,
       0,     0,    12,    13,     0,     0,     0,    14,     0,    15,
      16,     0,    17,     1,    18,    19,     0,    20,    21,    22,
      23,    24,    25,     0,     0,    26,     0,     2,     0,     0,
       0,     0,     3,     0,     0,     0,     0,     0,     0,     4,
       5,     6,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     7,     8,     9,    10,     0,    11,     0,     0,     0,
       0,     0,    12,    13,     0,     0,     0,    14,     0,    15,
      16,     0,    17,     1,    18,    19,     0,    20,    21,    22,
      23,    24,    25,     0,     0,    26,     0,     2,     0,     0,
       0,     0,     3,     0,     0,     0,     0,     0,     0,     4,
       5,     6,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     7,     8,     9,    10,     0,    11,     1,     0,     0,
       0,     0,    12,    13,     0,     0,     0,    14,     0,    15,
      16,     2,    17,     0,    18,    19,     3,    20,    21,    22,
      23,    24,    25,     0,     5,     6,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     7,     8,     9,    10,     0,
      11,     1,     0,     0,     0,     0,    12,    13,     0,     0,
       0,    14,     0,    15,    16,     2,    17,     0,    18,    19,
       3,    20,    21,    22,    23,    24,    25,     0,     5,     6,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     7,
       8,     9,    10,     0,    11,     0,     0,     0,     0,     0,
      12,    13,     0,     0,     0,    14,     0,    15,    16,     0,
      17,     0,    18,    19,     0,     0,    21,    22,    23,    24,
      25
};

static const yytype_int16 yycheck[] =
{
      17,     0,    19,   161,   131,     0,    43,   145,   131,   136,
     155,   100,    30,    30,   139,    87,    73,   191,    13,   220,
     221,   222,    37,   364,    49,    20,    76,    64,    27,    37,
      13,    43,    27,    34,     0,    86,    78,    20,    53,    34,
      35,    36,    37,    38,    45,    96,    37,    37,    43,   100,
     391,    34,    35,    36,    37,    38,    56,    17,    66,    19,
      47,    27,    37,    23,   136,    52,    37,    84,    19,    64,
      30,    96,    84,    42,    79,    66,    66,    77,    79,    80,
      79,    64,    81,    73,    79,   286,    81,    25,    35,    19,
     107,    66,    20,    73,    81,    66,    83,    66,    85,    46,
      28,   138,   139,    37,   155,   100,    74,    74,   145,    73,
      48,    39,    40,    41,    82,    82,    44,   100,    74,    81,
     245,    83,    50,    51,    74,    37,    82,    55,    74,    57,
      58,    94,    82,   184,   185,   152,    82,   154,    81,    67,
     191,    69,   159,   138,   139,   163,   163,   107,    73,    74,
     145,   202,   169,   204,   205,   206,   207,   208,   209,   210,
     211,   212,   213,   337,    81,   216,   217,   218,    81,    74,
      81,    84,   171,    94,    95,   174,   171,    82,    93,   174,
     354,   102,   103,   104,   105,    78,   275,   238,    81,    83,
      83,    85,   152,   351,   154,   227,   228,   229,   230,    75,
      76,    74,   219,   163,    77,   350,    95,   334,   245,   260,
     368,   334,    74,   171,     3,    77,   174,    96,    90,    91,
      92,    86,    87,    19,    73,    74,   223,   224,    19,   356,
     375,   248,    74,   356,    82,   272,   287,   254,   289,   225,
     226,    73,   231,   232,    94,    95,    40,    41,    71,    73,
     245,    82,   102,   103,   104,   105,    75,   395,    26,    73,
      81,    74,   407,    75,    84,     5,     6,     7,     8,     9,
      10,    11,    12,    13,    14,    83,    81,   272,    82,    82,
     275,    43,    84,    81,    74,    82,   337,   414,   248,    84,
     341,   414,   275,    78,    74,    43,    82,    81,    73,   350,
      82,    84,    75,   354,    82,    84,    73,    47,   345,    59,
     361,   161,    52,   364,    84,   366,    82,    73,    27,   248,
     154,    32,    32,    41,   375,    32,    32,    32,   345,   346,
      19,   348,    81,   272,   254,    75,   233,   351,   234,   237,
     391,    81,   245,    83,   235,    85,   345,   253,   236,   395,
     345,   138,   348,   159,    84,    -1,   407,    -1,    -1,    -1,
      -1,    -1,   379,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
     220,   221,   222,   223,   224,   225,   226,   227,   228,   229,
     230,   231,   232,   233,   234,   235,   236,   237,     1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    15,    16,    -1,    18,    19,    20,    21,    -1,
      23,    24,    -1,    -1,    27,    28,    29,    30,    31,    32,
      33,    -1,    -1,    -1,    37,    38,    39,    40,    41,    42,
      43,    44,    -1,    -1,    47,    -1,   286,    50,    51,    52,
      -1,    54,    55,    -1,    57,    58,    -1,    60,    -1,    62,
      63,    -1,    65,    66,    67,    68,    69,    70,    71,    -1,
      73,    -1,    -1,    76,    77,    -1,     1,    -1,    81,    -1,
      83,    -1,    -1,    86,    87,    88,    89,    -1,    -1,    -1,
      15,    16,    -1,    18,    19,    20,    21,    -1,    23,    24,
      -1,    -1,    27,    28,    29,    30,    31,    32,    33,    -1,
      -1,   351,    37,    38,    39,    40,    41,    42,    43,    44,
      -1,    -1,    47,    -1,    -1,    50,    51,    52,   368,    54,
      55,    -1,    57,    58,    -1,    60,    -1,    62,    63,    -1,
      65,    66,    67,    68,    69,    70,    71,    -1,    73,    -1,
      -1,    76,    77,     1,    -1,    -1,    81,    -1,    83,    -1,
      -1,    86,    87,    88,    89,    -1,    -1,    15,    16,    -1,
      18,    19,    20,    21,    -1,    23,    24,    -1,    -1,    27,
      28,    29,    30,    31,    32,    33,    -1,    -1,    -1,    37,
      38,    39,    40,    41,    42,    43,    44,    -1,    -1,    47,
      -1,    -1,    50,    51,    52,    -1,    54,    55,    -1,    57,
      58,    -1,    60,    -1,    62,    63,    -1,    65,    66,    67,
      68,    69,    70,    71,    -1,    73,    -1,    -1,    76,    77,
       1,    -1,    -1,    81,    -1,    83,    -1,    -1,    86,    87,
      88,    89,    -1,    -1,    15,    -1,    -1,    18,    19,    20,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    28,    29,    30,
      31,    32,    -1,    -1,    -1,    -1,    37,    -1,    39,    40,
      41,    42,    43,    44,    -1,    -1,    47,    -1,    -1,    50,
      51,    52,    -1,    -1,    55,    -1,    57,    58,    -1,    60,
      -1,    62,    63,    -1,    65,    66,    67,    68,    69,    70,
      -1,    -1,    73,    -1,    -1,     1,    -1,    -1,    -1,    -1,
      81,    -1,    -1,    -1,    -1,    86,    87,    88,    89,    15,
      -1,    -1,    18,    19,    20,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    28,    29,    30,    31,    32,    -1,    -1,    -1,
      -1,    37,    -1,    39,    40,    41,    42,    43,    44,    -1,
      -1,    47,    -1,    -1,    50,    51,    52,    -1,    -1,    55,
      -1,    57,    58,    -1,    60,    -1,    62,    63,    -1,    -1,
      66,    67,    68,    69,    70,    -1,    -1,    -1,    -1,    -1,
       1,    -1,    -1,    -1,    -1,    81,    -1,    -1,    -1,    -1,
      86,    87,    88,    89,    15,    16,    -1,    18,    19,    -1,
      21,    -1,    23,    24,    -1,    -1,    -1,    -1,    29,    30,
      31,    32,    33,    -1,    -1,    -1,    37,    38,    -1,    -1,
      -1,    42,    43,    -1,    -1,    -1,    47,    -1,    -1,    -1,
      -1,    52,    -1,    54,    -1,    -1,    -1,    -1,    -1,    60,
      -1,    62,    63,    -1,    -1,    66,    -1,    68,    -1,    70,
      71,    -1,    73,    -1,    -1,    76,     1,    -1,    -1,    -1,
      81,    -1,    83,    -1,    -1,    86,    87,    88,    89,    -1,
      15,    -1,    -1,    18,    19,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    29,    30,    31,    32,    -1,    -1,
      -1,    -1,    37,    -1,    -1,    -1,    -1,    42,    43,    -1,
      -1,    -1,    47,    -1,    -1,    -1,    -1,    52,    -1,    -1,
      -1,    56,    -1,    -1,    -1,    60,    -1,    62,    63,    -1,
       1,    66,    -1,    68,    -1,    70,    -1,    -1,    -1,    -1,
      -1,    76,    -1,    -1,    15,    -1,    81,    18,    19,    -1,
      -1,    86,    87,    88,    89,    -1,    -1,    -1,    29,    30,
      31,    32,    -1,    -1,    -1,    -1,    37,    -1,    -1,    -1,
      -1,    42,    43,    -1,    -1,    -1,    47,    -1,    -1,    -1,
      -1,    52,    -1,    -1,    -1,    56,    -1,    -1,    -1,    60,
      -1,    62,    63,    -1,     1,    66,    -1,    68,    -1,    70,
      -1,    -1,    -1,    -1,    -1,    76,    -1,    -1,    15,    -1,
      81,    18,    19,    -1,    -1,    86,    87,    88,    89,    -1,
      -1,    -1,    29,    30,    31,    32,    -1,    -1,    -1,    -1,
      37,    -1,    -1,    -1,    -1,    42,    43,    -1,    -1,    -1,
      47,    -1,    -1,    -1,    -1,    52,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    60,    -1,    62,    63,    -1,     1,    66,
      -1,    68,    -1,    70,    -1,    -1,    -1,    -1,    -1,    76,
      77,    -1,    15,    -1,    81,    18,    19,    -1,    -1,    86,
      87,    88,    89,    -1,    -1,    -1,    29,    30,    31,    32,
      -1,    -1,    -1,    -1,    37,    -1,    -1,    -1,    -1,    42,
      43,    -1,    -1,    -1,    47,    -1,    -1,    -1,    -1,    52,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    60,    -1,    62,
      63,    -1,     1,    66,    -1,    68,    -1,    70,    -1,    -1,
      73,    -1,    -1,    -1,    -1,    -1,    15,    -1,    81,    18,
      19,    -1,    -1,    86,    87,    88,    89,    -1,    -1,    -1,
      29,    30,    31,    32,    -1,    -1,    -1,    -1,    37,    -1,
      -1,    -1,    -1,    42,    43,    -1,    -1,    -1,    47,    -1,
      -1,    -1,    -1,    52,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    60,    -1,    62,    63,    -1,     1,    66,    -1,    68,
      -1,    70,    -1,    -1,    73,    -1,    -1,    -1,    -1,    -1,
      15,    -1,    81,    18,    19,    -1,    -1,    86,    87,    88,
      89,    -1,    -1,    -1,    29,    30,    31,    32,    -1,    -1,
      -1,    -1,    37,    -1,    -1,    -1,    -1,    42,    43,    -1,
      -1,    -1,    47,    -1,    -1,    -1,    -1,    52,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    60,    -1,    62,    63,    -1,
       1,    66,    -1,    68,    -1,    70,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    15,    -1,    81,    18,    19,    84,
      -1,    86,    87,    88,    89,    -1,    -1,    -1,    29,    30,
      31,    32,    -1,    -1,    -1,    -1,    37,    -1,    -1,    -1,
      -1,    42,    43,    -1,    -1,    -1,    47,    -1,    -1,    -1,
      -1,    52,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    60,
      -1,    62,    63,    -1,    -1,    66,    -1,    68,    -1,    70,
      -1,    -1,    -1,    -1,    -1,     1,    -1,    -1,    -1,    -1,
      81,    82,    -1,    -1,    -1,    86,    87,    88,    89,    15,
      -1,    -1,    18,    19,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    29,    30,    31,    32,    -1,    -1,    -1,
      -1,    37,    -1,    -1,    -1,    -1,    42,    43,    -1,    -1,
      -1,    47,    -1,    -1,    -1,    -1,    52,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    60,    -1,    62,    63,    -1,     1,
      66,    -1,    68,    -1,    70,    -1,    -1,    73,    -1,    -1,
      -1,    -1,    -1,    15,    -1,    81,    18,    19,    -1,    -1,
      86,    87,    88,    89,    -1,    -1,    -1,    29,    30,    31,
      32,    -1,    -1,    -1,    -1,    37,    -1,    -1,    -1,    -1,
      42,    43,    -1,    -1,    -1,    47,    -1,    -1,    -1,    -1,
      52,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    60,    -1,
      62,    63,    -1,     1,    66,    -1,    68,    -1,    70,    -1,
      -1,    -1,    -1,    -1,    76,    -1,    -1,    15,    -1,    81,
      18,    19,    -1,    -1,    86,    87,    88,    89,    -1,    -1,
      -1,    29,    30,    31,    32,    -1,    -1,    -1,    -1,    37,
      -1,    -1,    -1,    -1,    42,    43,    -1,    -1,    -1,    47,
      -1,    -1,    -1,    -1,    52,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    60,    -1,    62,    63,    -1,     1,    66,    -1,
      68,    -1,    70,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    15,    -1,    81,    18,    19,    84,    -1,    86,    87,
      88,    89,    -1,    -1,    -1,    29,    30,    31,    32,    -1,
      -1,    -1,    -1,    37,    -1,    -1,    -1,    -1,    42,    43,
      -1,    -1,    -1,    47,    -1,    -1,    -1,    -1,    52,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    60,    -1,    62,    63,
      -1,    -1,    66,    -1,    68,    -1,    70,    -1,    -1,    -1,
      -1,    -1,     1,    -1,    -1,    -1,    -1,    81,    82,    -1,
      -1,    -1,    86,    87,    88,    89,    15,    -1,    -1,    18,
      19,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      29,    30,    31,    32,    -1,    -1,    -1,    -1,    37,    -1,
      -1,    -1,    -1,    42,    43,    -1,    -1,    -1,    47,    -1,
      -1,    -1,    -1,    52,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    60,    -1,    62,    63,    -1,     1,    66,    -1,    68,
      -1,    70,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      15,    -1,    81,    18,    19,    -1,    -1,    86,    87,    88,
      89,    -1,    -1,    -1,    29,    30,    31,    32,    -1,    -1,
      -1,    -1,    37,    -1,    -1,    -1,    -1,    42,    43,    -1,
      -1,    -1,    47,    -1,    -1,    -1,    -1,    52,    -1,    -1,
       1,    -1,    -1,    -1,    -1,    60,    -1,    62,    63,    -1,
      -1,    66,    -1,    68,    15,    70,    -1,    -1,    -1,    20,
      -1,    -1,    -1,    -1,    -1,    -1,    81,    28,    29,    -1,
      -1,    86,    87,    88,    89,    -1,    -1,    -1,    39,    40,
      41,    42,    -1,    44,     1,    -1,    -1,    -1,    -1,    50,
      51,    -1,    -1,    -1,    55,    -1,    57,    58,    15,    60,
      -1,    62,    63,    20,    65,    66,    67,    68,    69,    70,
      27,    28,    29,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      37,    82,    39,    40,    41,    42,    -1,    44,     1,    -1,
      -1,    -1,    -1,    50,    51,    -1,    -1,    -1,    55,    -1,
      57,    58,    15,    60,    -1,    62,    63,    20,    65,    66,
      67,    68,    69,    70,    27,    28,    29,    -1,    -1,    -1,
      -1,    -1,    -1,    80,    -1,    -1,    39,    40,    41,    42,
      -1,    44,     1,    -1,    -1,    -1,    -1,    50,    51,    -1,
      -1,    -1,    55,    -1,    57,    58,    15,    60,    -1,    62,
      63,    20,    65,    66,    67,    68,    69,    70,    27,    28,
      29,    -1,    -1,    -1,    77,    -1,    -1,    -1,    -1,    -1,
      39,    40,    41,    42,    -1,    44,    -1,    -1,    -1,    -1,
      -1,    50,    51,    -1,    -1,    -1,    55,    -1,    57,    58,
      -1,    60,    -1,    62,    63,    -1,    65,    66,    67,    68,
      69,    70,     0,     1,    -1,    -1,    -1,    -1,    77,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    15,    -1,    -1,
      -1,    -1,    20,    -1,    -1,    -1,    -1,    -1,    -1,    27,
      28,    29,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    39,    40,    41,    42,    -1,    44,    -1,    -1,    -1,
      -1,    -1,    50,    51,    -1,    -1,    -1,    55,    -1,    57,
      58,    -1,    60,     1,    62,    63,    -1,    65,    66,    67,
      68,    69,    70,    -1,    -1,    73,    -1,    15,    -1,    -1,
      -1,    -1,    20,    -1,    -1,    -1,    -1,    -1,    -1,    27,
      28,    29,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    39,    40,    41,    42,    -1,    44,    -1,    -1,    -1,
      -1,    -1,    50,    51,    -1,    -1,    -1,    55,    -1,    57,
      58,    -1,    60,     1,    62,    63,    -1,    65,    66,    67,
      68,    69,    70,    -1,    -1,    73,    -1,    15,    -1,    -1,
      -1,    -1,    20,    -1,    -1,    -1,    -1,    -1,    -1,    27,
      28,    29,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    39,    40,    41,    42,    -1,    44,     1,    -1,    -1,
      -1,    -1,    50,    51,    -1,    -1,    -1,    55,    -1,    57,
      58,    15,    60,    -1,    62,    63,    20,    65,    66,    67,
      68,    69,    70,    -1,    28,    29,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    39,    40,    41,    42,    -1,
      44,     1,    -1,    -1,    -1,    -1,    50,    51,    -1,    -1,
      -1,    55,    -1,    57,    58,    15,    60,    -1,    62,    63,
      20,    65,    66,    67,    68,    69,    70,    -1,    28,    29,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    39,
      40,    41,    42,    -1,    44,    -1,    -1,    -1,    -1,    -1,
      50,    51,    -1,    -1,    -1,    55,    -1,    57,    58,    -1,
      60,    -1,    62,    63,    -1,    -1,    66,    67,    68,    69,
      70
};

/* YYSTOS[STATE-NUM] -- The symbol kind of the accessing symbol of
   state STATE-NUM.  */
static const yytype_uint8 yystos[] =
{
       0,     1,    15,    20,    27,    28,    29,    39,    40,    41,
      42,    44,    50,    51,    55,    57,    58,    60,    62,    63,
      65,    66,    67,    68,    69,    70,    73,    98,    99,   100,
     102,   103,   104,   108,   109,   110,   111,   112,   113,   114,
     116,   118,   160,   161,   191,    73,   103,    37,   117,   191,
     193,   117,   103,    42,   191,     0,    99,    66,    73,   105,
     106,   125,   126,   127,   129,   191,   193,    51,   109,   110,
     111,   112,   113,   103,   103,   103,   103,   103,    76,   115,
     172,   115,    16,    18,    19,    21,    23,    24,    30,    31,
      32,    33,    38,    43,    47,    52,    54,    71,    73,    77,
      81,    83,    86,    87,    88,    89,   100,   102,   108,   137,
     138,   139,   140,   145,   146,   147,   148,   149,   150,   151,
     152,   153,   154,   155,   156,   157,   158,   159,   162,   163,
     164,   165,   166,   167,   168,   169,   170,   171,   172,   174,
     175,   176,   177,   178,   179,   180,   184,   186,   188,   192,
     193,   194,    78,    73,    74,    75,    76,    79,   121,    78,
      81,    83,   101,   102,   103,   131,   132,   133,   134,    19,
     100,   119,   120,   160,   119,    73,   192,   193,    73,    73,
     108,   159,   162,    81,    81,    81,   140,   145,   145,    73,
     159,    81,   101,   103,   143,   159,    37,   145,   145,   145,
     145,   125,    81,    83,     5,     6,     7,     8,     9,    10,
      11,    12,    13,    14,    47,    52,    75,    81,    83,    85,
      90,    91,    92,    86,    87,    35,    46,    34,    45,    79,
      80,    25,    48,    93,    94,    95,     3,    49,    96,   163,
     164,   162,   163,    77,   173,   174,    77,   175,   102,   181,
     183,   184,    73,    74,    19,   189,   191,   193,   106,    56,
      76,   135,   159,   122,    53,   189,   190,    84,   128,   157,
     125,   130,    74,    82,    82,    74,   193,    77,   120,    77,
      73,    71,   159,   182,    73,   182,    82,    74,    82,    74,
      82,    81,    84,   144,   159,    43,    84,   159,   159,   159,
     159,   159,   159,   159,   159,   159,   159,   159,   141,   142,
     159,   159,    66,   187,   193,   146,   146,   146,   147,   147,
     148,   148,   149,   149,   149,   149,   150,   150,   151,   152,
     153,   154,   155,   159,    26,   173,   105,    73,   177,   138,
      56,    76,   107,   135,   136,   123,    81,    83,    85,    84,
      75,    83,   132,   101,    81,    82,    82,   146,   159,   159,
      43,    74,    82,    84,    81,    82,    74,    84,    78,   163,
     164,   182,   185,    74,    77,    74,    77,    80,   100,   193,
     193,    43,   187,   135,    84,   128,   182,   163,   164,    82,
     159,    81,   136,   159,   157,    73,    56,    77,    77,   135,
     193,    82,    84,    84,    82,    84,   136,    74,    82,   183,
      75,   124,    73,    82,    82,    59,    73,   163,   164
};

/* YYR1[RULE-NUM] -- Symbol kind of the left-hand side of rule RULE-NUM.  */
static const yytype_uint8 yyr1[] =
{
       0,    97,    98,    98,    99,    99,    99,   100,   100,   100,
     101,   102,   102,   103,   103,   103,   103,   103,   103,   103,
     104,   104,   104,   104,   104,   104,   104,   105,   105,   106,
     106,   106,   106,   106,   107,   107,   108,   108,   108,   108,
     108,   108,   108,   108,   108,   108,   109,   109,   109,   110,
     110,   111,   111,   112,   112,   113,   113,   113,   114,   114,
     114,   115,   116,   116,   116,   116,   117,   117,   118,   119,
     119,   120,   120,   122,   121,   123,   123,   123,   124,   124,
     125,   125,   126,   126,   126,   127,   127,   127,   127,   127,
     127,   127,   128,   129,   130,   130,   130,   131,   131,   132,
     132,   133,   133,   134,   134,   135,   135,   135,   136,   136,
     137,   137,   137,   138,   139,   139,   139,   139,   139,   139,
     139,   140,   140,   140,   140,   140,   140,   141,   141,   142,
     142,   143,   143,   144,   144,   145,   145,   145,   145,   145,
     145,   145,   146,   146,   147,   147,   147,   147,   148,   148,
     148,   149,   149,   149,   150,   150,   150,   150,   150,   151,
     151,   151,   152,   152,   153,   153,   154,   154,   155,   155,
     156,   156,   157,   157,   158,   159,   159,   159,   159,   159,
     159,   159,   159,   159,   159,   159,   159,   160,   160,   161,
     162,   162,   163,   163,   163,   163,   163,   163,   163,   163,
     164,   164,   164,   165,   165,   166,   166,   167,   167,   168,
     169,   169,   170,   171,   171,   172,   173,   174,   174,   175,
     175,   176,   176,   177,   178,   178,   178,   179,   179,   180,
     181,   181,   182,   183,   183,   184,   184,   185,   185,   186,
     186,   187,   187,   188,   189,   190,   190,   190,   191,   192,
     193,   194,   194,   194,   194,   194
};

/* YYR2[RULE-NUM] -- Number of symbols on the right-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr2[] =
{
       0,     2,     1,     2,     1,     1,     1,     2,     3,     2,
       2,     1,     2,     1,     2,     2,     2,     2,     2,     2,
       1,     2,     2,     2,     2,     2,     2,     1,     3,     1,
       3,     3,     5,     6,     1,     3,     1,     2,     2,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     4,     4,
       1,     1,     2,     4,     4,     2,     1,     1,     1,     1,
       2,     1,     1,     0,     4,     0,     2,     5,     0,     2,
       1,     2,     1,     3,     6,     1,     1,     3,     4,     3,
       3,     3,     1,     2,     0,     4,     3,     1,     3,     2,
       4,     0,     1,     1,     3,     1,     3,     4,     1,     3,
       1,     3,     2,     1,     1,     1,     3,     3,     4,     6,
       7,     1,     2,     2,     3,     4,     4,     0,     1,     1,
       3,     3,     3,     1,     3,     1,     2,     2,     2,     2,
       2,     2,     1,     4,     1,     3,     3,     3,     1,     3,
       3,     1,     3,     3,     1,     3,     3,     3,     3,     1,
       3,     3,     1,     3,     1,     3,     1,     3,     1,     3,
       1,     3,     1,     5,     1,     1,     3,     3,     3,     3,
       3,     3,     3,     3,     3,     3,     3,     3,     2,     3,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     2,
       1,     1,     2,     3,     6,     2,     3,     2,     2,     4,
       2,     4,     4,     3,     2,     1,     1,     1,     2,     1,
       1,     2,     1,     1,     5,     7,     8,     5,     8,     2,
       1,     2,     1,     1,     0,     1,     3,     1,     0,     3,
       2,     1,     1,     1,     1,     1,     3,     4,     1,     1,
       1,     1,     1,     1,     1,     1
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
#line 271 "parser.y"
                              { (yyval.dummy) = GlobalInitStatements(CurrentScope, (yyvsp[0].sc_stmt)); }
#line 1995 "parser.c"
    break;

  case 6: /* external_declaration: ';'  */
#line 274 "parser.y"
                              { (yyval.dummy) = 0; }
#line 2001 "parser.c"
    break;

  case 7: /* declaration: declaration_specifiers ';'  */
#line 278 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 2007 "parser.c"
    break;

  case 8: /* declaration: declaration_specifiers init_declarator_list ';'  */
#line 280 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[-1].sc_stmt); }
#line 2013 "parser.c"
    break;

  case 9: /* declaration: ERROR_SY ';'  */
#line 282 "parser.y"
                              { RecordErrorPos(Cg->tokenLoc); (yyval.sc_stmt) = NULL; }
#line 2019 "parser.c"
    break;

  case 10: /* abstract_declaration: abstract_declaration_specifiers abstract_declarator  */
#line 286 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[0].sc_decl); }
#line 2025 "parser.c"
    break;

  case 11: /* declaration_specifiers: abstract_declaration_specifiers  */
#line 293 "parser.y"
                              { (yyval.sc_type) = (yyvsp[0].sc_type); }
#line 2031 "parser.c"
    break;

  case 12: /* declaration_specifiers: TYPEDEF_SY abstract_declaration_specifiers  */
#line 295 "parser.y"
                              { SetTypeMisc(Cg->tokenLoc, &CurrentDeclTypeSpecs, TYPE_MISC_TYPEDEF); (yyval.sc_type) = (yyvsp[0].sc_type); }
#line 2037 "parser.c"
    break;

  case 13: /* abstract_declaration_specifiers: abstract_declaration_specifiers2  */
#line 300 "parser.y"
                              { (yyval.sc_type) = (yyvsp[0].sc_type); }
#line 2043 "parser.c"
    break;

  case 14: /* abstract_declaration_specifiers: type_qualifier abstract_declaration_specifiers  */
#line 302 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2049 "parser.c"
    break;

  case 15: /* abstract_declaration_specifiers: storage_class abstract_declaration_specifiers  */
#line 304 "parser.y"
                              { SetStorageClass(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2055 "parser.c"
    break;

  case 16: /* abstract_declaration_specifiers: type_domain abstract_declaration_specifiers  */
#line 306 "parser.y"
                              { SetTypeDomain(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2061 "parser.c"
    break;

  case 17: /* abstract_declaration_specifiers: in_out abstract_declaration_specifiers  */
#line 308 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2067 "parser.c"
    break;

  case 18: /* abstract_declaration_specifiers: function_specifier abstract_declaration_specifiers  */
#line 310 "parser.y"
                              { SetTypeMisc(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2073 "parser.c"
    break;

  case 19: /* abstract_declaration_specifiers: PACKED_SY abstract_declaration_specifiers  */
#line 312 "parser.y"
                              { SetTypePacked(Cg->tokenLoc, &CurrentDeclTypeSpecs); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2079 "parser.c"
    break;

  case 20: /* abstract_declaration_specifiers2: type_specifier  */
#line 317 "parser.y"
                              { (yyval.sc_type) = *SetDType(&CurrentDeclTypeSpecs, (yyvsp[0].sc_ptype)); }
#line 2085 "parser.c"
    break;

  case 21: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 type_qualifier  */
#line 319 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2091 "parser.c"
    break;

  case 22: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 storage_class  */
#line 321 "parser.y"
                              { SetStorageClass(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2097 "parser.c"
    break;

  case 23: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 type_domain  */
#line 323 "parser.y"
                              { SetTypeDomain(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2103 "parser.c"
    break;

  case 24: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 in_out  */
#line 325 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2109 "parser.c"
    break;

  case 25: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 function_specifier  */
#line 327 "parser.y"
                              { SetTypeMisc(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2115 "parser.c"
    break;

  case 26: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 PACKED_SY  */
#line 329 "parser.y"
                              { SetTypePacked(Cg->tokenLoc, &CurrentDeclTypeSpecs); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2121 "parser.c"
    break;

  case 27: /* init_declarator_list: init_declarator  */
#line 333 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2127 "parser.c"
    break;

  case 28: /* init_declarator_list: init_declarator_list ',' init_declarator  */
#line 335 "parser.y"
                              { (yyval.sc_stmt) = AddStmt((yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2133 "parser.c"
    break;

  case 29: /* init_declarator: declarator  */
#line 339 "parser.y"
                              { (yyval.sc_stmt) = Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_decl), NULL); }
#line 2139 "parser.c"
    break;

  case 30: /* init_declarator: declarator '=' initializer  */
#line 341 "parser.y"
                              { (yyval.sc_stmt) = Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[0].sc_expr)); }
#line 2145 "parser.c"
    break;

  case 31: /* init_declarator: declarator '=' SAMPLER_STATE_SY  */
#line 343 "parser.y"
                              { (yyval.sc_stmt) = Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), NULL); }
#line 2151 "parser.c"
    break;

  case 32: /* init_declarator: declarator '=' '{' sampler_state_list '}'  */
#line 345 "parser.y"
                              { (yyval.sc_stmt) = Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[-4].sc_decl), NULL); }
#line 2157 "parser.c"
    break;

  case 33: /* init_declarator: declarator '=' '{' sampler_state_list ',' '}'  */
#line 347 "parser.y"
                              { (yyval.sc_stmt) = Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[-5].sc_decl), NULL); }
#line 2163 "parser.c"
    break;

  case 36: /* type_specifier: INT_SY  */
#line 359 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, INT_SY); }
#line 2169 "parser.c"
    break;

  case 37: /* type_specifier: UNSIGNED_SY INT_SY  */
#line 361 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, INT_SY); }
#line 2175 "parser.c"
    break;

  case 38: /* type_specifier: UNSIGNED_SY type_identifier  */
#line 363 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, (yyvsp[0].sc_ident));
                                if (GetBase((yyval.sc_ptype)) != TYPE_BASE_INT)
                                    SemanticParseError(Cg->tokenLoc, ERROR_S_TYPE_NAME_EXPECTED,
                                                       GetAtomString(atable, (yyvsp[0].sc_ident)));
                              }
#line 2185 "parser.c"
    break;

  case 39: /* type_specifier: FLOAT_SY  */
#line 369 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, FLOAT_SY); }
#line 2191 "parser.c"
    break;

  case 40: /* type_specifier: VOID_SY  */
#line 371 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, VOID_SY); }
#line 2197 "parser.c"
    break;

  case 41: /* type_specifier: BOOLEAN_SY  */
#line 373 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, BOOLEAN_SY); }
#line 2203 "parser.c"
    break;

  case 42: /* type_specifier: TEXOBJ_SY  */
#line 375 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, TEXOBJ_SY); }
#line 2209 "parser.c"
    break;

  case 43: /* type_specifier: struct_or_connector_specifier  */
#line 377 "parser.y"
                              { (yyval.sc_ptype) = (yyvsp[0].sc_ptype); }
#line 2215 "parser.c"
    break;

  case 44: /* type_specifier: type_identifier  */
#line 379 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, (yyvsp[0].sc_ident)); }
#line 2221 "parser.c"
    break;

  case 45: /* type_specifier: error  */
#line 381 "parser.y"
                              { 
                                SemanticParseError(Cg->tokenLoc, ERROR_S_TYPE_NAME_EXPECTED,
                                                   GetAtomString(atable, Cg->mostRecentToken /* yychar */));
                                (yyval.sc_ptype) = UndefinedType;
                              }
#line 2231 "parser.c"
    break;

  case 46: /* type_qualifier: CONST_SY  */
#line 393 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_CONST; }
#line 2237 "parser.c"
    break;

  case 47: /* type_qualifier: ROW_MAJOR_SY  */
#line 395 "parser.y"
                              { (yyval.sc_int) = 0; }
#line 2243 "parser.c"
    break;

  case 48: /* type_qualifier: COLUMN_MAJOR_SY  */
#line 397 "parser.y"
                              { SemanticError(Cg->tokenLoc, ERROR___COLUMN_MAJOR); (yyval.sc_int) = 0; }
#line 2249 "parser.c"
    break;

  case 49: /* type_domain: UNIFORM_SY  */
#line 405 "parser.y"
                              { (yyval.sc_int) = TYPE_DOMAIN_UNIFORM; }
#line 2255 "parser.c"
    break;

  case 50: /* type_domain: VARYING_SY  */
#line 407 "parser.y"
                              { (yyval.sc_int) = TYPE_DOMAIN_VARYING; }
#line 2261 "parser.c"
    break;

  case 51: /* storage_class: STATIC_SY  */
#line 415 "parser.y"
                              { (yyval.sc_int) = (int) SC_STATIC; }
#line 2267 "parser.c"
    break;

  case 52: /* storage_class: EXTERN_SY  */
#line 417 "parser.y"
                              { (yyval.sc_int) = (int) SC_EXTERN; }
#line 2273 "parser.c"
    break;

  case 53: /* function_specifier: INLINE_SY  */
#line 425 "parser.y"
                              { (yyval.sc_int) = TYPE_MISC_INLINE; }
#line 2279 "parser.c"
    break;

  case 54: /* function_specifier: INTERNAL_SY  */
#line 427 "parser.y"
                              { (yyval.sc_int) = TYPE_MISC_INTERNAL; }
#line 2285 "parser.c"
    break;

  case 55: /* in_out: IN_SY  */
#line 435 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_IN; }
#line 2291 "parser.c"
    break;

  case 56: /* in_out: OUT_SY  */
#line 437 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_OUT; }
#line 2297 "parser.c"
    break;

  case 57: /* in_out: INOUT_SY  */
#line 439 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_INOUT; }
#line 2303 "parser.c"
    break;

  case 58: /* struct_or_connector_specifier: struct_or_connector_header struct_compound_header struct_declaration_list '}'  */
#line 448 "parser.y"
                              { (yyval.sc_ptype) = SetStructMembers(Cg->tokenLoc, (yyvsp[-3].sc_ptype), PopScope()); CheckImplements(Cg->tokenLoc, (yyval.sc_ptype)); }
#line 2309 "parser.c"
    break;

  case 59: /* struct_or_connector_specifier: untagged_struct_header struct_compound_header struct_declaration_list '}'  */
#line 450 "parser.y"
                              { (yyval.sc_ptype) = SetStructMembers(Cg->tokenLoc, (yyvsp[-3].sc_ptype), PopScope()); }
#line 2315 "parser.c"
    break;

  case 60: /* struct_or_connector_specifier: struct_or_connector_header  */
#line 452 "parser.y"
                              { (yyval.sc_ptype) = (yyvsp[0].sc_ptype); }
#line 2321 "parser.c"
    break;

  case 61: /* struct_compound_header: compound_header  */
#line 456 "parser.y"
                              { /* $0: the struct's header; its members are known (to its methods) at once */
                                CurrentScope->IsStructScope = 1;
                                CurrentScope->structType = (yyvsp[-1].sc_ptype);
                                if ((yyvsp[-1].sc_ptype) && IsCategory((yyvsp[-1].sc_ptype), TYPE_CATEGORY_STRUCT) && !(yyvsp[-1].sc_ptype)->str.members)
                                    (yyvsp[-1].sc_ptype)->str.members = CurrentScope;
                                (yyval.dummy) = (yyvsp[0].dummy); }
#line 2332 "parser.c"
    break;

  case 62: /* struct_or_connector_header: STRUCT_SY struct_identifier  */
#line 466 "parser.y"
                              { (yyval.sc_ptype) = StructHeader(Cg->tokenLoc, CurrentScope, 0, (yyvsp[0].sc_ident)); }
#line 2338 "parser.c"
    break;

  case 63: /* struct_or_connector_header: STRUCT_SY struct_identifier ':' semantics_identifier  */
#line 468 "parser.y"
                              { (yyval.sc_ptype) = StructHeader(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_ident), (yyvsp[-2].sc_ident)); }
#line 2344 "parser.c"
    break;

  case 64: /* struct_or_connector_header: STRUCT_SY struct_identifier ':' type_identifier  */
#line 470 "parser.y"
                              { (yyval.sc_ptype) = ImplementsHeader(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_ident), (yyvsp[-2].sc_ident)); }
#line 2350 "parser.c"
    break;

  case 65: /* struct_or_connector_header: INTERFACE_SY struct_identifier  */
#line 472 "parser.y"
                              { (yyval.sc_ptype) = InterfaceHeader(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_ident)); }
#line 2356 "parser.c"
    break;

  case 68: /* untagged_struct_header: STRUCT_SY  */
#line 480 "parser.y"
                              { (yyval.sc_ptype) = StructHeader(Cg->tokenLoc, CurrentScope, 0, 0); }
#line 2362 "parser.c"
    break;

  case 71: /* struct_declaration: declaration  */
#line 488 "parser.y"
                            { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2368 "parser.c"
    break;

  case 72: /* struct_declaration: function_definition  */
#line 490 "parser.y"
                            { EndMethodDefinition(); (yyval.sc_stmt) = NULL; }
#line 2374 "parser.c"
    break;

  case 73: /* $@1: %empty  */
#line 508 "parser.y"
                              { PushScope(NewScope()); }
#line 2380 "parser.c"
    break;

  case 74: /* annotation: '<' $@1 annotation_decl_list '>'  */
#line 509 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[-1].sc_stmt); PopScope(); }
#line 2386 "parser.c"
    break;

  case 75: /* annotation_decl_list: %empty  */
#line 513 "parser.y"
                              { (yyval.sc_stmt) = 0; }
#line 2392 "parser.c"
    break;

  case 77: /* annotation_decl_list: annotation_decl_list identifier identifier annotation_string ';'  */
#line 516 "parser.y"
                              { StringAnnotation(Cg->tokenLoc, (yyvsp[-3].sc_ident)); (yyval.sc_stmt) = (yyvsp[-4].sc_stmt); }
#line 2398 "parser.c"
    break;

  case 80: /* declarator: semantic_declarator  */
#line 528 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[0].sc_decl); }
#line 2404 "parser.c"
    break;

  case 81: /* declarator: semantic_declarator annotation  */
#line 530 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[-1].sc_decl); }
#line 2410 "parser.c"
    break;

  case 82: /* semantic_declarator: basic_declarator  */
#line 534 "parser.y"
                              { (yyval.sc_decl) = Declarator(Cg->tokenLoc, (yyvsp[0].sc_decl), 0); }
#line 2416 "parser.c"
    break;

  case 83: /* semantic_declarator: basic_declarator ':' semantics_name  */
#line 536 "parser.y"
                              { (yyval.sc_decl) = Declarator(Cg->tokenLoc, (yyvsp[-2].sc_decl), SemanticName(Cg->tokenLoc, (yyvsp[0].sc_ident))); }
#line 2422 "parser.c"
    break;

  case 84: /* semantic_declarator: basic_declarator ':' REGISTER_SY '(' identifier ')'  */
#line 538 "parser.y"
                              { (yyval.sc_decl) = Declarator(Cg->tokenLoc, (yyvsp[-5].sc_decl), RegisterSemantic(Cg->tokenLoc, (yyvsp[-1].sc_ident))); }
#line 2428 "parser.c"
    break;

  case 85: /* basic_declarator: identifier  */
#line 542 "parser.y"
                              { (yyval.sc_decl) = NewDeclNode(Cg->tokenLoc, (yyvsp[0].sc_ident), &CurrentDeclTypeSpecs); }
#line 2434 "parser.c"
    break;

  case 86: /* basic_declarator: TYPEIDENT_SY  */
#line 544 "parser.y"
                              { (yyval.sc_decl) = NewDeclNode(Cg->tokenLoc, (yyvsp[0].sc_ident), &CurrentDeclTypeSpecs); }
#line 2440 "parser.c"
    break;

  case 87: /* basic_declarator: type_identifier COLONCOLON_SY identifier  */
#line 546 "parser.y"
                              { (yyval.sc_decl) = MethodDeclarator(Cg->tokenLoc, (yyvsp[-2].sc_ident), (yyvsp[0].sc_ident)); }
#line 2446 "parser.c"
    break;

  case 88: /* basic_declarator: basic_declarator '[' array_size ']'  */
#line 548 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-3].sc_decl), (yyvsp[-1].sc_int), 0); }
#line 2452 "parser.c"
    break;

  case 89: /* basic_declarator: basic_declarator '[' ']'  */
#line 550 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-2].sc_decl), 0 , 1); }
#line 2458 "parser.c"
    break;

  case 90: /* basic_declarator: function_decl_header parameter_list ')'  */
#line 552 "parser.y"
                              { (yyval.sc_decl) = SetFunTypeParams(CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[-1].sc_decl), (yyvsp[-1].sc_decl)); }
#line 2464 "parser.c"
    break;

  case 91: /* basic_declarator: function_decl_header abstract_parameter_list ')'  */
#line 554 "parser.y"
                              { (yyval.sc_decl) = SetFunTypeParams(CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[-1].sc_decl), NULL); }
#line 2470 "parser.c"
    break;

  case 92: /* array_size: conditional_expression  */
#line 558 "parser.y"
                              { (yyval.sc_int) = ArraySize(Cg->tokenLoc, (yyvsp[0].sc_expr)); }
#line 2476 "parser.c"
    break;

  case 93: /* function_decl_header: basic_declarator '('  */
#line 562 "parser.y"
                              { (yyval.sc_decl) = FunctionDeclHeader(&(yyvsp[-1].sc_decl)->loc, CurrentScope, (yyvsp[-1].sc_decl)); }
#line 2482 "parser.c"
    break;

  case 94: /* abstract_declarator: %empty  */
#line 566 "parser.y"
                              { (yyval.sc_decl) = NewDeclNode(Cg->tokenLoc, 0, &CurrentDeclTypeSpecs); }
#line 2488 "parser.c"
    break;

  case 95: /* abstract_declarator: abstract_declarator '[' array_size ']'  */
#line 568 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-3].sc_decl), (yyvsp[-1].sc_int), 0); }
#line 2494 "parser.c"
    break;

  case 96: /* abstract_declarator: abstract_declarator '[' ']'  */
#line 570 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-2].sc_decl), 0 , 1); }
#line 2500 "parser.c"
    break;

  case 97: /* parameter_list: parameter_declaration  */
#line 587 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[0].sc_decl); }
#line 2506 "parser.c"
    break;

  case 98: /* parameter_list: parameter_list ',' parameter_declaration  */
#line 589 "parser.y"
                              { (yyval.sc_decl) = AddDecl((yyvsp[-2].sc_decl), (yyvsp[0].sc_decl)); }
#line 2512 "parser.c"
    break;

  case 99: /* parameter_declaration: declaration_specifiers declarator  */
#line 593 "parser.y"
                              { (yyval.sc_decl) = Param_Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_decl), NULL); }
#line 2518 "parser.c"
    break;

  case 100: /* parameter_declaration: declaration_specifiers declarator '=' initializer  */
#line 595 "parser.y"
                              { (yyval.sc_decl) = Param_Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[0].sc_expr)); }
#line 2524 "parser.c"
    break;

  case 101: /* abstract_parameter_list: %empty  */
#line 599 "parser.y"
                              { (yyval.sc_decl) = NULL; }
#line 2530 "parser.c"
    break;

  case 103: /* non_empty_abstract_parameter_list: abstract_declaration  */
#line 604 "parser.y"
                              {
                                if (IsVoid(&(yyvsp[0].sc_decl)->type.type))
                                    CurrentScope->HasVoidParameter = 1;
                                (yyval.sc_decl) = (yyvsp[0].sc_decl);
                              }
#line 2540 "parser.c"
    break;

  case 104: /* non_empty_abstract_parameter_list: non_empty_abstract_parameter_list ',' abstract_declaration  */
#line 610 "parser.y"
                              {
                                if (CurrentScope->HasVoidParameter || IsVoid(&(yyvsp[-2].sc_decl)->type.type)) {
                                    SemanticError(Cg->tokenLoc, ERROR___VOID_NOT_ONLY_PARAM);
                                }
                                (yyval.sc_decl) = AddDecl((yyvsp[-2].sc_decl), (yyvsp[0].sc_decl));
                              }
#line 2551 "parser.c"
    break;

  case 105: /* initializer: expression  */
#line 623 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[0].sc_expr)); }
#line 2557 "parser.c"
    break;

  case 106: /* initializer: '{' initializer_list '}'  */
#line 625 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[-1].sc_expr)); }
#line 2563 "parser.c"
    break;

  case 107: /* initializer: '{' initializer_list ',' '}'  */
#line 627 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[-2].sc_expr)); }
#line 2569 "parser.c"
    break;

  case 108: /* initializer_list: initializer  */
#line 631 "parser.y"
                              { (yyval.sc_expr) = InitializerList(Cg->tokenLoc, (yyvsp[0].sc_expr), NULL); }
#line 2575 "parser.c"
    break;

  case 109: /* initializer_list: initializer_list ',' initializer  */
#line 633 "parser.y"
                              { (yyval.sc_expr) = InitializerList(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2581 "parser.c"
    break;

  case 110: /* variable: basic_variable  */
#line 645 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[0].sc_expr); }
#line 2587 "parser.c"
    break;

  case 111: /* variable: scope_identifier COLONCOLON_SY basic_variable  */
#line 647 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[0].sc_expr); }
#line 2593 "parser.c"
    break;

  case 112: /* variable: COLONCOLON_SY variable_identifier  */
#line 649 "parser.y"
                              { (yyval.sc_expr) = GlobalVariable(Cg->tokenLoc, (yyvsp[0].sc_ident)); }
#line 2599 "parser.c"
    break;

  case 113: /* basic_variable: variable_identifier  */
#line 653 "parser.y"
                              { (yyval.sc_expr) = BasicVariable(Cg->tokenLoc, (yyvsp[0].sc_ident)); }
#line 2605 "parser.c"
    break;

  case 116: /* primary_expression: '(' expression ')'  */
#line 663 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[-1].sc_expr); }
#line 2611 "parser.c"
    break;

  case 117: /* primary_expression: '(' comma_expression ')'  */
#line 665 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[-1].sc_expr); }
#line 2617 "parser.c"
    break;

  case 118: /* primary_expression: type_specifier '(' expression_list ')'  */
#line 667 "parser.y"
                              { (yyval.sc_expr) = NewVectorConstructor(Cg->tokenLoc, (yyvsp[-3].sc_ptype), (yyvsp[-1].sc_expr)); }
#line 2623 "parser.c"
    break;

  case 119: /* primary_expression: type_specifier '[' ']' '(' initializer_list ')'  */
#line 669 "parser.y"
                              { (yyval.sc_expr) = NewArrayConstructor(Cg->tokenLoc, (yyvsp[-5].sc_ptype), 0, (yyvsp[-1].sc_expr)); }
#line 2629 "parser.c"
    break;

  case 120: /* primary_expression: type_specifier '[' INTCONST_SY ']' '(' initializer_list ')'  */
#line 671 "parser.y"
                              { (yyval.sc_expr) = NewArrayConstructor(Cg->tokenLoc, (yyvsp[-6].sc_ptype), (yyvsp[-4].sc_int), (yyvsp[-1].sc_expr)); }
#line 2635 "parser.c"
    break;

  case 122: /* postfix_expression: postfix_expression PLUSPLUS_SY  */
#line 680 "parser.y"
                              { (yyval.sc_expr) = NewIncDecOperator(POSTINC_OP, (yyvsp[-1].sc_expr)); }
#line 2641 "parser.c"
    break;

  case 123: /* postfix_expression: postfix_expression MINUSMINUS_SY  */
#line 682 "parser.y"
                              { (yyval.sc_expr) = NewIncDecOperator(POSTDEC_OP, (yyvsp[-1].sc_expr)); }
#line 2647 "parser.c"
    break;

  case 124: /* postfix_expression: postfix_expression '.' member_identifier  */
#line 684 "parser.y"
                              { (yyval.sc_expr) = NewMemberSelectorOrSwizzleOrWriteMaskOperator(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_ident)); }
#line 2653 "parser.c"
    break;

  case 125: /* postfix_expression: postfix_expression '[' expression ']'  */
#line 686 "parser.y"
                              { (yyval.sc_expr) = NewIndexOperator(Cg->tokenLoc, (yyvsp[-3].sc_expr), (yyvsp[-1].sc_expr)); }
#line 2659 "parser.c"
    break;

  case 126: /* postfix_expression: postfix_expression '(' actual_argument_list ')'  */
#line 688 "parser.y"
                              { (yyval.sc_expr) = NewFunctionCallOperator(Cg->tokenLoc, (yyvsp[-3].sc_expr), (yyvsp[-1].sc_expr)); }
#line 2665 "parser.c"
    break;

  case 127: /* actual_argument_list: %empty  */
#line 692 "parser.y"
                                { (yyval.sc_expr) = NULL; }
#line 2671 "parser.c"
    break;

  case 129: /* non_empty_argument_list: expression  */
#line 697 "parser.y"
                              { (yyval.sc_expr) = ArgumentList(Cg->tokenLoc, NULL, (yyvsp[0].sc_expr)); }
#line 2677 "parser.c"
    break;

  case 130: /* non_empty_argument_list: non_empty_argument_list ',' expression  */
#line 699 "parser.y"
                              { (yyval.sc_expr) = ArgumentList(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2683 "parser.c"
    break;

  case 131: /* comma_expression: expression ',' expression  */
#line 704 "parser.y"
                              { (yyval.sc_expr) = NewCommaOperator(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2689 "parser.c"
    break;

  case 132: /* comma_expression: comma_expression ',' expression  */
#line 706 "parser.y"
                              { (yyval.sc_expr) = NewCommaOperator(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2695 "parser.c"
    break;

  case 133: /* expression_list: expression  */
#line 710 "parser.y"
                              { (yyval.sc_expr) = ExpressionList(Cg->tokenLoc, NULL, (yyvsp[0].sc_expr)); }
#line 2701 "parser.c"
    break;

  case 134: /* expression_list: expression_list ',' expression  */
#line 712 "parser.y"
                              { (yyval.sc_expr) = ExpressionList(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2707 "parser.c"
    break;

  case 136: /* unary_expression: PLUSPLUS_SY unary_expression  */
#line 721 "parser.y"
                              { (yyval.sc_expr) = NewIncDecOperator(PREINC_OP, (yyvsp[0].sc_expr)); }
#line 2713 "parser.c"
    break;

  case 137: /* unary_expression: MINUSMINUS_SY unary_expression  */
#line 723 "parser.y"
                              { (yyval.sc_expr) = NewIncDecOperator(PREDEC_OP, (yyvsp[0].sc_expr)); }
#line 2719 "parser.c"
    break;

  case 138: /* unary_expression: '+' unary_expression  */
#line 725 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, POS_OP, '+', (yyvsp[0].sc_expr), 0); }
#line 2725 "parser.c"
    break;

  case 139: /* unary_expression: '-' unary_expression  */
#line 727 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, NEG_OP, '-', (yyvsp[0].sc_expr), 0); }
#line 2731 "parser.c"
    break;

  case 140: /* unary_expression: '!' unary_expression  */
#line 729 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, BNOT_OP, '!', (yyvsp[0].sc_expr), 0); }
#line 2737 "parser.c"
    break;

  case 141: /* unary_expression: '~' unary_expression  */
#line 731 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, NOT_OP, '~', (yyvsp[0].sc_expr), 1); }
#line 2743 "parser.c"
    break;

  case 143: /* cast_expression: '(' abstract_declaration ')' cast_expression  */
#line 743 "parser.y"
                              { (yyval.sc_expr) = NewCastOperator(Cg->tokenLoc, (yyvsp[0].sc_expr), GetTypePointer(&(yyvsp[-2].sc_decl)->loc, &(yyvsp[-2].sc_decl)->type)); }
#line 2749 "parser.c"
    break;

  case 145: /* multiplicative_expression: multiplicative_expression '*' cast_expression  */
#line 752 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, MUL_OP, '*', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2755 "parser.c"
    break;

  case 146: /* multiplicative_expression: multiplicative_expression '/' cast_expression  */
#line 754 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, DIV_OP, '/', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2761 "parser.c"
    break;

  case 147: /* multiplicative_expression: multiplicative_expression '%' cast_expression  */
#line 756 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, MOD_OP, '%', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2767 "parser.c"
    break;

  case 149: /* additive_expression: additive_expression '+' multiplicative_expression  */
#line 765 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, ADD_OP, '+', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2773 "parser.c"
    break;

  case 150: /* additive_expression: additive_expression '-' multiplicative_expression  */
#line 767 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, SUB_OP, '-', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2779 "parser.c"
    break;

  case 152: /* shift_expression: shift_expression LL_SY additive_expression  */
#line 776 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, SHL_OP, LL_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2785 "parser.c"
    break;

  case 153: /* shift_expression: shift_expression GG_SY additive_expression  */
#line 778 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, SHR_OP, GG_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2791 "parser.c"
    break;

  case 155: /* relational_expression: relational_expression '<' shift_expression  */
#line 787 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, LT_OP, '<', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2797 "parser.c"
    break;

  case 156: /* relational_expression: relational_expression '>' shift_expression  */
#line 789 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, GT_OP, '>', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2803 "parser.c"
    break;

  case 157: /* relational_expression: relational_expression LE_SY shift_expression  */
#line 791 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, LE_OP, LE_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2809 "parser.c"
    break;

  case 158: /* relational_expression: relational_expression GE_SY shift_expression  */
#line 793 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, GE_OP, GE_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2815 "parser.c"
    break;

  case 160: /* equality_expression: equality_expression EQ_SY relational_expression  */
#line 802 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, EQ_OP, EQ_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2821 "parser.c"
    break;

  case 161: /* equality_expression: equality_expression NE_SY relational_expression  */
#line 804 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, NE_OP, NE_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2827 "parser.c"
    break;

  case 163: /* AND_expression: AND_expression '&' equality_expression  */
#line 813 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, AND_OP, '&', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2833 "parser.c"
    break;

  case 165: /* exclusive_OR_expression: exclusive_OR_expression '^' AND_expression  */
#line 822 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, XOR_OP, '^', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2839 "parser.c"
    break;

  case 167: /* inclusive_OR_expression: inclusive_OR_expression '|' exclusive_OR_expression  */
#line 831 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, OR_OP, '|', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2845 "parser.c"
    break;

  case 169: /* logical_AND_expression: logical_AND_expression AND_SY inclusive_OR_expression  */
#line 840 "parser.y"
                              { (yyval.sc_expr) = NewBinaryBooleanOperator(Cg->tokenLoc, BAND_OP, AND_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2851 "parser.c"
    break;

  case 171: /* logical_OR_expression: logical_OR_expression OR_SY logical_AND_expression  */
#line 849 "parser.y"
                              { (yyval.sc_expr) = NewBinaryBooleanOperator(Cg->tokenLoc, BOR_OP, OR_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2857 "parser.c"
    break;

  case 173: /* conditional_expression: conditional_test '?' expression ':' conditional_expression  */
#line 858 "parser.y"
                              { (yyval.sc_expr) = NewConditionalOperator(Cg->tokenLoc, (yyvsp[-4].sc_expr), (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2863 "parser.c"
    break;

  case 174: /* conditional_test: logical_OR_expression  */
#line 862 "parser.y"
                              {  (yyval.sc_expr) = CheckBooleanExpr(Cg->tokenLoc, (yyvsp[0].sc_expr), 1); }
#line 2869 "parser.c"
    break;

  case 176: /* expression: postfix_expression '=' expression  */
#line 871 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGN_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2875 "parser.c"
    break;

  case 177: /* expression: postfix_expression ASSIGNMINUS_SY expression  */
#line 873 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNMINUS_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2881 "parser.c"
    break;

  case 178: /* expression: postfix_expression ASSIGNMOD_SY expression  */
#line 875 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNMOD_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2887 "parser.c"
    break;

  case 179: /* expression: postfix_expression ASSIGNPLUS_SY expression  */
#line 877 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNPLUS_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2893 "parser.c"
    break;

  case 180: /* expression: postfix_expression ASSIGNSLASH_SY expression  */
#line 879 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNSLASH_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2899 "parser.c"
    break;

  case 181: /* expression: postfix_expression ASSIGNSTAR_SY expression  */
#line 881 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNSTAR_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2905 "parser.c"
    break;

  case 182: /* expression: postfix_expression ASSIGNAND_SY expression  */
#line 883 "parser.y"
                              { (yyval.sc_expr) = NewBitAssignmentExpr(Cg->tokenLoc, AND_OP, '&', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2911 "parser.c"
    break;

  case 183: /* expression: postfix_expression ASSIGNOR_SY expression  */
#line 885 "parser.y"
                              { (yyval.sc_expr) = NewBitAssignmentExpr(Cg->tokenLoc, OR_OP, '|', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2917 "parser.c"
    break;

  case 184: /* expression: postfix_expression ASSIGNXOR_SY expression  */
#line 887 "parser.y"
                              { (yyval.sc_expr) = NewBitAssignmentExpr(Cg->tokenLoc, XOR_OP, '^', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2923 "parser.c"
    break;

  case 185: /* expression: postfix_expression ASSIGNSHL_SY expression  */
#line 889 "parser.y"
                              { (yyval.sc_expr) = NewBitAssignmentExpr(Cg->tokenLoc, SHL_OP, LL_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2929 "parser.c"
    break;

  case 186: /* expression: postfix_expression ASSIGNSHR_SY expression  */
#line 891 "parser.y"
                              { (yyval.sc_expr) = NewBitAssignmentExpr(Cg->tokenLoc, SHR_OP, GG_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2935 "parser.c"
    break;

  case 187: /* function_definition: function_definition_header block_item_list '}'  */
#line 899 "parser.y"
                              { DefineFunction(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[-1].sc_stmt)); PopScope(); }
#line 2941 "parser.c"
    break;

  case 188: /* function_definition: function_definition_header '}'  */
#line 901 "parser.y"
                              { DefineFunction(Cg->tokenLoc, CurrentScope, (yyvsp[-1].sc_decl), NULL); PopScope(); }
#line 2947 "parser.c"
    break;

  case 189: /* function_definition_header: declaration_specifiers declarator '{'  */
#line 905 "parser.y"
                              { (yyval.sc_decl) = Function_Definition_Header(Cg->tokenLoc, (yyvsp[-1].sc_decl)); }
#line 2953 "parser.c"
    break;

  case 199: /* balanced_statement: statement_attribute balanced_statement  */
#line 924 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2959 "parser.c"
    break;

  case 202: /* dangling_statement: statement_attribute dangling_statement  */
#line 930 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2965 "parser.c"
    break;

  case 205: /* discard_statement: DISCARD_SY ';'  */
#line 943 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewDiscardStmt(Cg->tokenLoc, NULL); }
#line 2971 "parser.c"
    break;

  case 206: /* discard_statement: DISCARD_SY expression ';'  */
#line 945 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewDiscardStmt(Cg->tokenLoc, CheckBooleanExpr(Cg->tokenLoc, (yyvsp[-1].sc_expr), 1)); }
#line 2977 "parser.c"
    break;

  case 207: /* jump_statement: BREAK_SY ';'  */
#line 953 "parser.y"
                              { (yyval.sc_stmt) = NewJumpStmt(Cg->tokenLoc, BREAK_STMT); }
#line 2983 "parser.c"
    break;

  case 208: /* jump_statement: CONTINUE_SY ';'  */
#line 955 "parser.y"
                              { (yyval.sc_stmt) = NewJumpStmt(Cg->tokenLoc, CONTINUE_STMT); }
#line 2989 "parser.c"
    break;

  case 209: /* if_statement: if_header balanced_statement ELSE_SY balanced_statement  */
#line 963 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) SetThenElseStmts(Cg->tokenLoc, (yyvsp[-3].sc_stmt), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2995 "parser.c"
    break;

  case 210: /* dangling_if: if_header statement  */
#line 967 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) SetThenElseStmts(Cg->tokenLoc, (yyvsp[-1].sc_stmt), (yyvsp[0].sc_stmt), NULL); }
#line 3001 "parser.c"
    break;

  case 211: /* dangling_if: if_header balanced_statement ELSE_SY dangling_statement  */
#line 969 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) SetThenElseStmts(Cg->tokenLoc, (yyvsp[-3].sc_stmt), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 3007 "parser.c"
    break;

  case 212: /* if_header: IF_SY '(' boolean_scalar_expression ')'  */
#line 973 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewIfStmt(Cg->tokenLoc, (yyvsp[-1].sc_expr), NULL, NULL); ; }
#line 3013 "parser.c"
    break;

  case 213: /* compound_statement: compound_header block_item_list compound_tail  */
#line 981 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewBlockStmt(Cg->tokenLoc, (yyvsp[-1].sc_stmt)); }
#line 3019 "parser.c"
    break;

  case 214: /* compound_statement: compound_header compound_tail  */
#line 983 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 3025 "parser.c"
    break;

  case 215: /* compound_header: '{'  */
#line 987 "parser.y"
                              { PushScope(NewScope()); CurrentScope->funindex = NextFunctionIndex; }
#line 3031 "parser.c"
    break;

  case 216: /* compound_tail: '}'  */
#line 991 "parser.y"
                              {
                                if (Cg->options.DumpParseTree)
                                    PrintScopeDeclarations();
                                PopScope();
                              }
#line 3041 "parser.c"
    break;

  case 218: /* block_item_list: block_item_list block_item  */
#line 1000 "parser.y"
                              { (yyval.sc_stmt) = AddStmt((yyvsp[-1].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 3047 "parser.c"
    break;

  case 220: /* block_item: statement  */
#line 1005 "parser.y"
                              { (yyval.sc_stmt) = CheckStmt((yyvsp[0].sc_stmt)); }
#line 3053 "parser.c"
    break;

  case 221: /* expression_statement: for_expression ';'  */
#line 1013 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[-1].sc_stmt) && (yyvsp[-1].sc_stmt)->exprst.next ? (stmt *) NewBlockStmt(Cg->tokenLoc, (yyvsp[-1].sc_stmt)) : (yyvsp[-1].sc_stmt); }
#line 3059 "parser.c"
    break;

  case 222: /* expression_statement: ';'  */
#line 1015 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 3065 "parser.c"
    break;

  case 223: /* expression_statement2: expression  */
#line 1019 "parser.y"
                              { (yyval.sc_stmt) = ExpressionStmt(Cg->tokenLoc, (yyvsp[0].sc_expr)); }
#line 3071 "parser.c"
    break;

  case 224: /* iteration_statement: WHILE_SY '(' boolean_scalar_expression ')' balanced_statement  */
#line 1027 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, WHILE_STMT, NULL, (yyvsp[-2].sc_expr), NULL, (yyvsp[0].sc_stmt)); }
#line 3077 "parser.c"
    break;

  case 225: /* iteration_statement: DO_SY statement WHILE_SY '(' boolean_scalar_expression ')' ';'  */
#line 1029 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, DO_STMT, NULL, (yyvsp[-2].sc_expr), NULL, (yyvsp[-5].sc_stmt)); }
#line 3083 "parser.c"
    break;

  case 226: /* iteration_statement: for_header for_init_opt ';' boolean_expression_opt ';' for_expression_opt ')' balanced_statement  */
#line 1031 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, FOR_STMT, (yyvsp[-6].sc_stmt), (yyvsp[-4].sc_expr), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); PopScope(); }
#line 3089 "parser.c"
    break;

  case 227: /* dangling_iteration: WHILE_SY '(' boolean_scalar_expression ')' dangling_statement  */
#line 1035 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, WHILE_STMT, NULL, (yyvsp[-2].sc_expr), NULL, (yyvsp[0].sc_stmt)); }
#line 3095 "parser.c"
    break;

  case 228: /* dangling_iteration: for_header for_init_opt ';' boolean_expression_opt ';' for_expression_opt ')' dangling_statement  */
#line 1037 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, FOR_STMT, (yyvsp[-6].sc_stmt), (yyvsp[-4].sc_expr), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); PopScope(); }
#line 3101 "parser.c"
    break;

  case 229: /* for_header: FOR_SY '('  */
#line 1042 "parser.y"
                              { PushScope(NewScope()); CurrentScope->funindex = NextFunctionIndex; (yyval.dummy) = 0; }
#line 3107 "parser.c"
    break;

  case 231: /* for_init_opt: declaration_specifiers init_declarator_list  */
#line 1047 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 3113 "parser.c"
    break;

  case 232: /* boolean_scalar_expression: expression  */
#line 1052 "parser.y"
                              {  (yyval.sc_expr) = CheckBooleanExpr(Cg->tokenLoc, (yyvsp[0].sc_expr), 0); }
#line 3119 "parser.c"
    break;

  case 234: /* for_expression_opt: %empty  */
#line 1057 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 3125 "parser.c"
    break;

  case 236: /* for_expression: for_expression ',' expression_statement2  */
#line 1062 "parser.y"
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
#line 3141 "parser.c"
    break;

  case 238: /* boolean_expression_opt: %empty  */
#line 1077 "parser.y"
                              { (yyval.sc_expr) = NULL; }
#line 3147 "parser.c"
    break;

  case 239: /* return_statement: RETURN_SY expression ';'  */
#line 1085 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewReturnStmt(Cg->tokenLoc, CurrentScope, (yyvsp[-1].sc_expr)); }
#line 3153 "parser.c"
    break;

  case 240: /* return_statement: RETURN_SY ';'  */
#line 1087 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewReturnStmt(Cg->tokenLoc, CurrentScope, NULL); }
#line 3159 "parser.c"
    break;

  case 246: /* semantics_name: semantics_name '.' member_identifier  */
#line 1106 "parser.y"
                              { (yyval.sc_ident) = JoinSemantic((yyvsp[-2].sc_ident), (yyvsp[0].sc_ident), 0); }
#line 3165 "parser.c"
    break;

  case 247: /* semantics_name: semantics_name '[' INTCONST_SY ']'  */
#line 1108 "parser.y"
                              { (yyval.sc_ident) = JoinSemantic((yyvsp[-3].sc_ident), 0, (yyvsp[-1].sc_int)); }
#line 3171 "parser.c"
    break;

  case 251: /* constant: INTCONST_SY  */
#line 1121 "parser.y"
                              { (yyval.sc_expr) = (expr *) NewIConstNode(ICONST_OP, (yyvsp[0].sc_int), TYPE_BASE_CINT); }
#line 3177 "parser.c"
    break;

  case 252: /* constant: CFLOATCONST_SY  */
#line 1123 "parser.y"
                              { int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, ' ');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 3185 "parser.c"
    break;

  case 253: /* constant: FLOATCONST_SY  */
#line 1127 "parser.y"
                              { int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, 'f');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 3193 "parser.c"
    break;

  case 254: /* constant: FLOATHCONST_SY  */
#line 1131 "parser.y"
                              { int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, 'h');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 3201 "parser.c"
    break;

  case 255: /* constant: FLOATXCONST_SY  */
#line 1135 "parser.y"
                              {int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, 'x');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 3209 "parser.c"
    break;


#line 3213 "parser.c"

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

#line 1151 "parser.y"


