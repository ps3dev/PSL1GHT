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
  YYSYMBOL_VARYING_SY = 62,                /* VARYING_SY  */
  YYSYMBOL_VOID_SY = 63,                   /* VOID_SY  */
  YYSYMBOL_WHILE_SY = 64,                  /* WHILE_SY  */
  YYSYMBOL_FIRST_USER_TOKEN_SY = 65,       /* FIRST_USER_TOKEN_SY  */
  YYSYMBOL_66_ = 66,                       /* ';'  */
  YYSYMBOL_67_ = 67,                       /* ','  */
  YYSYMBOL_68_ = 68,                       /* '='  */
  YYSYMBOL_69_ = 69,                       /* '}'  */
  YYSYMBOL_70_ = 70,                       /* ':'  */
  YYSYMBOL_71_ = 71,                       /* '<'  */
  YYSYMBOL_72_ = 72,                       /* '>'  */
  YYSYMBOL_73_ = 73,                       /* '('  */
  YYSYMBOL_74_ = 74,                       /* ')'  */
  YYSYMBOL_75_ = 75,                       /* '['  */
  YYSYMBOL_76_ = 76,                       /* ']'  */
  YYSYMBOL_77_ = 77,                       /* '{'  */
  YYSYMBOL_78_ = 78,                       /* '.'  */
  YYSYMBOL_79_ = 79,                       /* '+'  */
  YYSYMBOL_80_ = 80,                       /* '-'  */
  YYSYMBOL_81_ = 81,                       /* '!'  */
  YYSYMBOL_82_ = 82,                       /* '~'  */
  YYSYMBOL_83_ = 83,                       /* '*'  */
  YYSYMBOL_84_ = 84,                       /* '/'  */
  YYSYMBOL_85_ = 85,                       /* '%'  */
  YYSYMBOL_86_ = 86,                       /* '&'  */
  YYSYMBOL_87_ = 87,                       /* '^'  */
  YYSYMBOL_88_ = 88,                       /* '|'  */
  YYSYMBOL_89_ = 89,                       /* '?'  */
  YYSYMBOL_YYACCEPT = 90,                  /* $accept  */
  YYSYMBOL_compilation_unit = 91,          /* compilation_unit  */
  YYSYMBOL_external_declaration = 92,      /* external_declaration  */
  YYSYMBOL_declaration = 93,               /* declaration  */
  YYSYMBOL_abstract_declaration = 94,      /* abstract_declaration  */
  YYSYMBOL_declaration_specifiers = 95,    /* declaration_specifiers  */
  YYSYMBOL_abstract_declaration_specifiers = 96, /* abstract_declaration_specifiers  */
  YYSYMBOL_abstract_declaration_specifiers2 = 97, /* abstract_declaration_specifiers2  */
  YYSYMBOL_init_declarator_list = 98,      /* init_declarator_list  */
  YYSYMBOL_init_declarator = 99,           /* init_declarator  */
  YYSYMBOL_type_specifier = 100,           /* type_specifier  */
  YYSYMBOL_type_qualifier = 101,           /* type_qualifier  */
  YYSYMBOL_type_domain = 102,              /* type_domain  */
  YYSYMBOL_storage_class = 103,            /* storage_class  */
  YYSYMBOL_function_specifier = 104,       /* function_specifier  */
  YYSYMBOL_in_out = 105,                   /* in_out  */
  YYSYMBOL_struct_or_connector_specifier = 106, /* struct_or_connector_specifier  */
  YYSYMBOL_struct_compound_header = 107,   /* struct_compound_header  */
  YYSYMBOL_struct_or_connector_header = 108, /* struct_or_connector_header  */
  YYSYMBOL_struct_identifier = 109,        /* struct_identifier  */
  YYSYMBOL_untagged_struct_header = 110,   /* untagged_struct_header  */
  YYSYMBOL_struct_declaration_list = 111,  /* struct_declaration_list  */
  YYSYMBOL_struct_declaration = 112,       /* struct_declaration  */
  YYSYMBOL_annotation = 113,               /* annotation  */
  YYSYMBOL_114_1 = 114,                    /* $@1  */
  YYSYMBOL_annotation_decl_list = 115,     /* annotation_decl_list  */
  YYSYMBOL_annotation_string = 116,        /* annotation_string  */
  YYSYMBOL_declarator = 117,               /* declarator  */
  YYSYMBOL_semantic_declarator = 118,      /* semantic_declarator  */
  YYSYMBOL_basic_declarator = 119,         /* basic_declarator  */
  YYSYMBOL_array_size = 120,               /* array_size  */
  YYSYMBOL_function_decl_header = 121,     /* function_decl_header  */
  YYSYMBOL_abstract_declarator = 122,      /* abstract_declarator  */
  YYSYMBOL_parameter_list = 123,           /* parameter_list  */
  YYSYMBOL_parameter_declaration = 124,    /* parameter_declaration  */
  YYSYMBOL_abstract_parameter_list = 125,  /* abstract_parameter_list  */
  YYSYMBOL_non_empty_abstract_parameter_list = 126, /* non_empty_abstract_parameter_list  */
  YYSYMBOL_initializer = 127,              /* initializer  */
  YYSYMBOL_initializer_list = 128,         /* initializer_list  */
  YYSYMBOL_variable = 129,                 /* variable  */
  YYSYMBOL_basic_variable = 130,           /* basic_variable  */
  YYSYMBOL_primary_expression = 131,       /* primary_expression  */
  YYSYMBOL_postfix_expression = 132,       /* postfix_expression  */
  YYSYMBOL_actual_argument_list = 133,     /* actual_argument_list  */
  YYSYMBOL_non_empty_argument_list = 134,  /* non_empty_argument_list  */
  YYSYMBOL_comma_expression = 135,         /* comma_expression  */
  YYSYMBOL_expression_list = 136,          /* expression_list  */
  YYSYMBOL_unary_expression = 137,         /* unary_expression  */
  YYSYMBOL_cast_expression = 138,          /* cast_expression  */
  YYSYMBOL_multiplicative_expression = 139, /* multiplicative_expression  */
  YYSYMBOL_additive_expression = 140,      /* additive_expression  */
  YYSYMBOL_shift_expression = 141,         /* shift_expression  */
  YYSYMBOL_relational_expression = 142,    /* relational_expression  */
  YYSYMBOL_equality_expression = 143,      /* equality_expression  */
  YYSYMBOL_AND_expression = 144,           /* AND_expression  */
  YYSYMBOL_exclusive_OR_expression = 145,  /* exclusive_OR_expression  */
  YYSYMBOL_inclusive_OR_expression = 146,  /* inclusive_OR_expression  */
  YYSYMBOL_logical_AND_expression = 147,   /* logical_AND_expression  */
  YYSYMBOL_logical_OR_expression = 148,    /* logical_OR_expression  */
  YYSYMBOL_conditional_expression = 149,   /* conditional_expression  */
  YYSYMBOL_conditional_test = 150,         /* conditional_test  */
  YYSYMBOL_expression = 151,               /* expression  */
  YYSYMBOL_function_definition = 152,      /* function_definition  */
  YYSYMBOL_function_definition_header = 153, /* function_definition_header  */
  YYSYMBOL_statement = 154,                /* statement  */
  YYSYMBOL_balanced_statement = 155,       /* balanced_statement  */
  YYSYMBOL_dangling_statement = 156,       /* dangling_statement  */
  YYSYMBOL_statement_attribute = 157,      /* statement_attribute  */
  YYSYMBOL_discard_statement = 158,        /* discard_statement  */
  YYSYMBOL_jump_statement = 159,           /* jump_statement  */
  YYSYMBOL_if_statement = 160,             /* if_statement  */
  YYSYMBOL_dangling_if = 161,              /* dangling_if  */
  YYSYMBOL_if_header = 162,                /* if_header  */
  YYSYMBOL_compound_statement = 163,       /* compound_statement  */
  YYSYMBOL_compound_header = 164,          /* compound_header  */
  YYSYMBOL_compound_tail = 165,            /* compound_tail  */
  YYSYMBOL_block_item_list = 166,          /* block_item_list  */
  YYSYMBOL_block_item = 167,               /* block_item  */
  YYSYMBOL_expression_statement = 168,     /* expression_statement  */
  YYSYMBOL_expression_statement2 = 169,    /* expression_statement2  */
  YYSYMBOL_iteration_statement = 170,      /* iteration_statement  */
  YYSYMBOL_dangling_iteration = 171,       /* dangling_iteration  */
  YYSYMBOL_for_header = 172,               /* for_header  */
  YYSYMBOL_for_init_opt = 173,             /* for_init_opt  */
  YYSYMBOL_boolean_scalar_expression = 174, /* boolean_scalar_expression  */
  YYSYMBOL_for_expression_opt = 175,       /* for_expression_opt  */
  YYSYMBOL_for_expression = 176,           /* for_expression  */
  YYSYMBOL_boolean_expression_opt = 177,   /* boolean_expression_opt  */
  YYSYMBOL_return_statement = 178,         /* return_statement  */
  YYSYMBOL_member_identifier = 179,        /* member_identifier  */
  YYSYMBOL_scope_identifier = 180,         /* scope_identifier  */
  YYSYMBOL_semantics_identifier = 181,     /* semantics_identifier  */
  YYSYMBOL_type_identifier = 182,          /* type_identifier  */
  YYSYMBOL_variable_identifier = 183,      /* variable_identifier  */
  YYSYMBOL_identifier = 184,               /* identifier  */
  YYSYMBOL_constant = 185                  /* constant  */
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
#define YYFINAL  50
/* YYLAST -- Last index in YYTABLE.  */
#define YYLAST   1725

/* YYNTOKENS -- Number of terminals.  */
#define YYNTOKENS  90
/* YYNNTS -- Number of nonterminals.  */
#define YYNNTS  96
/* YYNRULES -- Number of rules.  */
#define YYNRULES  235
/* YYNSTATES -- Number of states.  */
#define YYNSTATES  377

/* YYMAXUTOK -- Last valid token kind.  */
#define YYMAXUTOK   320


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
       2,     2,     2,    81,     2,     2,     2,    85,    86,     2,
      73,    74,    83,    79,    67,    80,    78,    84,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,    70,    66,
      71,    68,    72,    89,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,    75,     2,    76,    87,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,    77,    88,    69,    82,     2,     2,     2,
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
      65
};

#if YYDEBUG
/* YYRLINE[YYN] -- Source line where rule number YYN was defined.  */
static const yytype_int16 yyrline[] =
{
       0,   254,   254,   255,   262,   264,   267,   269,   271,   275,
     282,   284,   289,   291,   293,   295,   297,   299,   301,   306,
     308,   310,   312,   314,   316,   318,   322,   324,   328,   330,
     338,   340,   342,   344,   346,   348,   350,   352,   364,   366,
     368,   376,   384,   386,   394,   396,   404,   406,   408,   417,
     419,   421,   425,   435,   437,   439,   441,   445,   446,   449,
     453,   454,   457,   459,   478,   478,   483,   484,   485,   489,
     490,   497,   499,   503,   505,   507,   511,   513,   515,   517,
     519,   521,   523,   527,   531,   536,   537,   539,   556,   558,
     562,   564,   569,   570,   573,   579,   592,   594,   596,   600,
     602,   614,   616,   620,   628,   629,   630,   632,   634,   642,
     643,   645,   647,   649,   651,   656,   657,   660,   662,   667,
     669,   673,   675,   683,   684,   686,   688,   690,   692,   694,
     702,   706,   714,   715,   717,   719,   727,   728,   730,   738,
     739,   741,   749,   750,   752,   754,   756,   764,   765,   767,
     775,   776,   784,   785,   793,   794,   802,   803,   811,   812,
     820,   821,   825,   833,   844,   846,   850,   858,   859,   862,
     863,   864,   865,   866,   867,   868,   869,   873,   874,   875,
     880,   881,   888,   890,   898,   900,   908,   912,   914,   918,
     926,   928,   932,   936,   944,   945,   949,   950,   958,   959,
     963,   965,   967,   969,   971,   973,   975,   983,   985,   987,
     991,   993,   998,  1002,  1003,  1008,  1012,  1014,  1017,  1018,
    1032,  1034,  1041,  1043,  1051,  1052,  1055,  1058,  1061,  1064,
    1067,  1070,  1072,  1076,  1080,  1084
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
  "VARYING_SY", "VOID_SY", "WHILE_SY", "FIRST_USER_TOKEN_SY", "';'", "','",
  "'='", "'}'", "':'", "'<'", "'>'", "'('", "')'", "'['", "']'", "'{'",
  "'.'", "'+'", "'-'", "'!'", "'~'", "'*'", "'/'", "'%'", "'&'", "'^'",
  "'|'", "'?'", "$accept", "compilation_unit", "external_declaration",
  "declaration", "abstract_declaration", "declaration_specifiers",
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

#define YYPACT_NINF (-234)

#define yypact_value_is_default(Yyn) \
  ((Yyn) == YYPACT_NINF)

#define YYTABLE_NINF (-229)

#define yytable_value_is_error(Yyn) \
  0

/* YYPACT[STATE-NUM] -- Index in YYTABLE of the portion describing
   STATE-NUM.  */
static const yytype_int16 yypact[] =
{
    1576,  -234,  -234,  -234,   -38,  -234,  -234,  -234,  -234,  -234,
    -234,  -234,  -234,  1662,  -234,  -234,  -234,    27,  -234,    27,
    1662,  -234,  -234,  -234,  1533,  -234,  -234,     8,  -234,   193,
    -234,  1662,  1662,  1662,  1662,  1662,  -234,   -35,   -35,  -234,
     394,  -234,  -234,  -234,  -234,   -24,  -234,  -234,  -234,  -234,
    -234,  -234,    55,  -234,    -2,  -234,    33,     9,    73,  1336,
      82,  -234,  -234,  -234,  -234,  -234,  -234,  -234,  -234,  -234,
    -234,  -234,  -234,  -234,  1576,  -234,  1576,    18,  -234,    32,
     796,   735,  -234,  -234,  -234,    51,    60,  -234,  1234,  1234,
     847,    76,  -234,  -234,   662,    75,  1234,  1234,  1234,  1234,
    -234,     8,    79,  -234,  -234,  -234,  1347,  -234,  -234,    72,
      59,    30,     4,     6,    77,    85,    57,   173,   -22,  -234,
      88,  -234,  -234,  -234,  -234,   735,  -234,  -234,  -234,  -234,
     735,  -234,   467,   540,  -234,  -234,   113,  -234,  -234,   601,
    -234,   167,  -234,   169,  -234,    27,  -234,    31,   898,  -234,
    -234,  -234,    25,  -234,   959,  -234,    31,    34,    21,  -234,
     111,   120,   156,  -234,  1447,  -234,  -234,  1490,  -234,  -234,
    -234,    79,   -17,   125,   128,  -234,  1285,  1285,  -234,  -234,
    -234,   129,  1285,   122,  -234,    38,    41,    58,  -234,  -234,
    -234,  -234,   126,  1285,  1285,  1285,  1285,  1285,  1285,  -234,
    -234,  1285,  1020,  1285,    40,  1285,  1285,  1285,  1285,  1285,
    1285,  1285,  1285,  1285,  1285,  1285,  1285,  1285,  1285,  1285,
    1285,  1285,  1285,  1285,  -234,  -234,  -234,   177,  -234,  -234,
     467,  -234,  -234,  -234,    31,  -234,   133,  -234,   134,   156,
    -234,  -234,  -234,  -234,   898,  -234,  -234,  -234,   130,  -234,
    -234,   136,  -234,   137,   127,  1619,  -234,  -234,  1662,  -234,
    -234,  -234,  -234,  -234,   140,  -234,   132,  -234,   135,  1285,
    1285,  -234,  1285,  -234,   172,  -234,    49,  -234,  -234,  -234,
    -234,  -234,  -234,  -234,   141,   147,  -234,   144,  -234,  -234,
    -234,  -234,  -234,  -234,    72,    72,    59,    59,    30,    30,
      30,    30,     4,     4,     6,    77,    85,    57,   173,   151,
     735,  -234,   150,  1071,  1285,  -234,  -234,  -234,    37,  1404,
     156,  -234,   898,  1122,  -234,  -234,  1285,  -234,   735,  -234,
    -234,  -234,   148,  1285,  -234,  -234,  1285,  -234,  1285,  -234,
    -234,  -234,   157,  -234,   274,  -234,  -234,  -234,   156,   160,
    -234,  -234,   154,   161,  -234,  -234,   155,  -234,  -234,  -234,
    1183,  -234,  -234,   139,  -234,  -234,   170,  -234,   163,   187,
     175,  -234,   735,  -234,  -234,  -234,  -234
};

/* YYDEFACT[STATE-NUM] -- Default reduction number in state STATE-NUM.
   Performed when YYTABLE does not specify something else to do.  Zero
   means the default is an error.  */
static const yytype_uint8 yydefact[] =
{
       0,    37,    33,    38,     0,    43,    31,    46,    44,    48,
      30,    45,    47,     0,    39,    40,    42,    59,    34,     0,
       0,   228,    41,    32,     0,     2,     4,     0,    10,    12,
      19,     0,     0,     0,     0,     0,    35,    51,     0,     5,
       0,    36,     8,    18,   230,    53,    58,    57,    56,    11,
       1,     3,    77,     6,     0,    26,    28,    71,    73,     0,
       0,    76,    25,    20,    22,    21,    24,    23,    13,    15,
      14,    17,    16,   192,     0,    52,     0,     0,   232,     0,
       0,     0,   233,   234,   235,     0,     0,   231,     0,     0,
       0,     0,   199,   165,     0,     0,     0,     0,     0,     0,
     196,     0,    19,   104,   101,   109,   123,   130,   132,   136,
     139,   142,   147,   150,   152,   154,   156,   158,   160,   163,
       0,   201,   197,   167,   168,     0,   170,   171,   174,   177,
       0,   169,     0,     0,   194,   172,     0,   173,   178,     0,
     175,     0,   103,   229,   105,     0,     7,     0,     0,   166,
      64,    72,     0,    84,     0,    94,     0,    85,     0,    88,
       0,    93,     0,    62,     0,    60,    63,     0,   184,   185,
     182,     0,   123,     0,     0,   212,     0,     0,   125,   124,
     223,     0,     0,     0,    85,     0,     0,     0,   126,   127,
     128,   129,    28,     0,     0,     0,     0,     0,     0,   111,
     110,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,   176,   179,   187,   167,   193,   191,
       0,   164,   195,   198,     0,   218,     0,   213,   216,     0,
      54,    55,   227,    27,     0,    29,    96,    66,     0,    74,
      80,     0,    83,    90,     9,     0,    81,    82,     0,    78,
      49,    61,    50,   183,     0,   215,     0,   222,     0,     0,
       0,   107,     0,   106,     0,   180,     0,   121,   202,   203,
     204,   205,   206,   200,     0,   116,   117,     0,   225,   112,
     224,   133,   134,   135,   137,   138,   141,   140,   146,   145,
     143,   144,   148,   149,   151,   153,   155,   157,   159,     0,
       0,   190,   214,     0,     0,   102,   229,    99,     0,     0,
       0,    79,     0,     0,    89,    95,     0,   189,     0,   131,
     120,   119,     0,     0,   108,   114,     0,   113,     0,   186,
     188,   220,     0,   219,     0,    97,    65,    67,     0,     0,
      91,    87,     0,     0,   207,   210,     0,   122,   118,   161,
       0,    98,   100,    69,    75,    86,     0,   181,     0,     0,
       0,   208,     0,    70,    68,   209,   211
};

/* YYPGOTO[NTERM-NUM].  */
static const yytype_int16 yypgoto[] =
{
    -234,  -234,   218,     7,   -80,   -30,    19,  -234,    15,   103,
       3,   222,   224,   227,   228,   230,  -234,   231,  -234,   241,
    -234,   200,   -13,  -234,  -234,  -234,  -234,   -12,  -234,  -234,
     -45,  -234,  -234,  -234,    26,  -234,  -234,  -233,  -234,  -234,
      43,  -234,   -40,  -234,  -234,  -234,  -234,    29,  -187,   -50,
     -49,   -93,   -51,    61,    64,    65,    69,    74,  -234,  -141,
    -234,    70,    24,  -234,   -60,  -124,  -117,  -234,  -234,  -234,
    -234,  -234,  -234,  -234,   131,    50,   159,  -116,  -234,  -134,
    -234,  -234,  -234,  -234,  -173,   -74,  -234,  -234,  -234,  -234,
    -234,   142,    28,  -234,   -15,  -234
};

/* YYDEFGOTO[NTERM-NUM].  */
static const yytype_int16 yydefgoto[] =
{
       0,    24,    25,   100,   155,    27,    28,    29,    54,    55,
     171,    31,    32,    33,    34,    35,    36,    74,    37,    45,
      38,   164,   165,   151,   247,   319,   370,   192,    57,    58,
     251,    59,   254,   158,   159,   160,   161,   245,   318,   103,
     104,   105,   172,   284,   285,   185,   276,   107,   108,   109,
     110,   111,   112,   113,   114,   115,   116,   117,   118,   119,
     120,   121,   166,    40,   122,   123,   124,   125,   126,   127,
     128,   129,   130,   131,   132,   229,   133,   134,   135,   136,
     137,   138,   139,   236,   266,   237,   238,   342,   140,   289,
     141,   240,    41,   142,   143,   144
};

/* YYTABLE[YYPACT[STATE-NUM]] -- What to do in state STATE-NUM.  If
   positive, shift that token.  If negative, reduce the rule whose
   number is the opposite.  If YYTABLE_NINF, syntax error.  */
static const yytype_int16 yytable[] =
{
     106,   224,    47,    30,    47,   235,   227,    26,   225,   268,
     101,   317,    61,   252,   183,    56,    30,   232,   291,   292,
     293,   174,   222,    30,    39,   199,   216,    30,    42,   156,
     200,    26,    43,   212,    30,    30,    30,    30,    30,    49,
      44,   106,    73,   102,   213,    46,   145,    46,    39,   217,
      68,    69,    70,    71,    72,    60,   202,    44,   203,    44,
     210,   204,    30,    44,   146,   147,   -10,  -162,    52,  -228,
     226,   211,    44,   248,    53,   214,   215,    30,   157,    30,
     150,   163,   329,   163,   168,   106,    61,    21,   255,   350,
     106,    52,   106,   106,   -10,   256,   162,   102,   169,   106,
     288,   148,   101,   101,   344,   270,   345,   187,   272,   234,
     149,   362,   271,   184,   232,   273,   333,   178,   179,   298,
     299,   300,   301,   334,   175,   188,   189,   190,   191,    60,
     242,   274,    61,   176,   275,   102,   102,   242,   208,   209,
     341,    61,   102,   152,   253,   220,   153,   259,   154,   182,
     173,   261,   193,   353,   261,   205,   206,   207,   294,   295,
     181,   296,   297,   218,   186,   302,   303,    30,    75,    75,
      30,   163,   219,   241,   163,    60,   221,   223,   325,   233,
     343,   239,   252,  -226,    60,   257,   339,   258,    44,   290,
     106,   263,   264,   340,   148,   267,   269,   359,   310,   313,
     101,   314,   323,   320,   354,   322,   327,   369,     3,   328,
     332,   355,   321,   326,   336,   335,     5,   147,   246,    61,
     337,   338,   356,   360,   316,   156,   235,     7,     8,     9,
     365,   367,    11,   102,   364,   366,   371,   372,    12,    62,
     373,   374,    51,    14,    15,    16,   265,   186,   375,   312,
     243,    63,   265,    64,    22,   376,    65,    66,    30,    67,
      48,    30,    60,   277,   278,   279,   280,   281,   282,    76,
     106,   283,   286,   287,   106,     1,   167,   184,   352,   304,
     311,   324,   315,   305,     2,   306,   368,    78,   106,   101,
     307,   230,     0,   309,   249,     0,   308,     0,     6,    82,
      83,    84,     0,     0,   348,   349,    44,     0,     0,     0,
       0,    10,    87,     0,   246,     0,    88,     0,     0,     0,
     106,    89,    30,     0,     0,     0,   347,     0,    17,     0,
      18,    19,   106,   363,    21,     0,     0,    23,     0,     0,
     330,     0,   331,   361,     0,     0,     0,    94,     0,     0,
       0,   244,     0,    96,    97,    98,    99,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,   265,     0,     0,     0,     0,     0,     0,
       0,     0,   246,     0,     0,     1,   265,     0,     0,     0,
       0,     0,     0,   357,     2,    77,   358,    78,     0,     3,
      79,     0,    80,    81,   246,     0,     4,     5,     6,    82,
      83,    84,    85,     0,     0,     0,    44,    86,     7,     8,
       9,    10,    87,    11,     0,     0,    88,     0,     0,    12,
      13,    89,     0,    90,    14,    15,    16,     0,    17,     0,
      18,    19,     0,    20,    21,    22,     0,    23,    91,     0,
      92,     0,     0,    93,     0,     0,     0,    94,     1,    95,
       0,    73,     0,    96,    97,    98,    99,     2,    77,     0,
      78,     0,     3,    79,     0,    80,    81,     0,     0,     4,
       5,     6,    82,    83,    84,    85,     0,     0,     0,    44,
      86,     7,     8,     9,    10,    87,    11,     0,     0,    88,
       0,     0,    12,    13,    89,     0,    90,    14,    15,    16,
       0,    17,     0,    18,    19,     0,    20,    21,    22,     0,
      23,    91,     0,    92,     0,     0,   228,     0,     0,     0,
      94,     1,    95,     0,    73,     0,    96,    97,    98,    99,
       2,    77,     0,    78,     0,     3,    79,     0,    80,    81,
       0,     0,     4,     5,     6,    82,    83,    84,    85,     0,
       0,     0,    44,    86,     7,     8,     9,    10,    87,    11,
       0,     0,    88,     0,     0,    12,    13,    89,     0,    90,
      14,    15,    16,     0,    17,     0,    18,    19,     0,    20,
      21,    22,     1,    23,    91,     0,    92,     0,     0,   231,
       0,     2,     0,    94,    78,    95,     3,    73,     0,    96,
      97,    98,    99,     0,     5,     6,    82,    83,    84,     0,
       0,     0,     0,    44,     0,     7,     8,     9,    10,    87,
      11,     0,     0,    88,     0,     0,    12,    13,    89,     0,
       0,    14,    15,    16,     0,    17,     0,    18,    19,     0,
      20,    21,    22,     1,    23,     0,     0,  -217,     0,     0,
       0,     0,     2,     0,    94,    78,     0,     3,     0,     0,
      96,    97,    98,    99,     0,     5,     6,    82,    83,    84,
       0,     0,     0,     0,    44,     0,     7,     8,     9,    10,
      87,    11,     0,     0,    88,     0,     0,    12,    13,    89,
       0,     0,    14,    15,    16,     0,    17,     0,    18,    19,
       0,     0,    21,    22,     0,    23,     0,     0,     0,     0,
       0,     0,     0,     0,     0,    94,     1,     0,     0,     0,
       0,    96,    97,    98,    99,     2,    77,     0,    78,     0,
       0,    79,     0,    80,    81,     0,     0,     0,     0,     6,
      82,    83,    84,    85,     0,     0,     0,    44,    86,     0,
       0,     0,    10,    87,     0,     0,     0,    88,     0,     0,
       0,     0,    89,     0,    90,     0,     0,     0,     0,    17,
       0,    18,    19,     0,     0,    21,     0,     1,    23,    91,
       0,    92,     0,     0,     0,     0,     2,     0,    94,    78,
      95,     0,    73,     0,    96,    97,    98,    99,     0,     0,
       6,    82,    83,    84,     0,     0,     0,     0,    44,     0,
       0,     0,     0,    10,    87,     0,     0,     0,    88,     0,
       0,     0,     0,    89,     0,     0,     0,     0,     1,     0,
      17,     0,    18,    19,     0,     0,    21,     2,     0,    23,
      78,     0,   170,     0,     0,     0,     0,     0,     0,    94,
       0,     6,    82,    83,    84,    96,    97,    98,    99,    44,
       0,     0,     0,     0,    10,    87,     0,     0,     0,    88,
       0,     0,     0,     0,    89,     0,     0,     0,     0,     1,
       0,    17,     0,    18,    19,     0,     0,    21,     2,     0,
      23,    78,     0,   180,     0,     0,     0,     0,     0,     0,
      94,     0,     6,    82,    83,    84,    96,    97,    98,    99,
      44,     0,     0,     0,     0,    10,    87,     0,     0,     0,
      88,     0,     0,     0,     0,    89,     0,     0,     0,     0,
       0,     0,    17,     0,    18,    19,     0,     0,    21,     0,
       1,    23,     0,     0,     0,     0,     0,     0,     0,     2,
       0,    94,    78,     0,     0,   244,     0,    96,    97,    98,
      99,     0,     0,     6,    82,    83,    84,     0,     0,     0,
       0,    44,     0,     0,     0,     0,    10,    87,     0,     0,
       0,    88,     0,     0,     0,     0,    89,     0,     0,     0,
       0,     0,     0,    17,     0,    18,    19,     0,     0,    21,
       0,     1,    23,     0,     0,     0,     0,     0,     0,     0,
       2,     0,    94,    78,     0,   250,     0,     0,    96,    97,
      98,    99,     0,     0,     6,    82,    83,    84,     0,     0,
       0,     0,    44,     0,     0,     0,     0,    10,    87,     0,
       0,     0,    88,     0,     0,     0,     0,    89,     0,     0,
       0,     0,     1,     0,    17,     0,    18,    19,     0,     0,
      21,     2,     0,    23,    78,     0,     0,     0,     0,     0,
       0,     0,     0,    94,  -115,     6,    82,    83,    84,    96,
      97,    98,    99,    44,     0,     0,     0,     0,    10,    87,
       0,     0,     0,    88,     0,     0,     0,     0,    89,     0,
       0,     0,     0,     1,     0,    17,     0,    18,    19,     0,
       0,    21,     2,     0,    23,    78,     0,  -221,     0,     0,
       0,     0,     0,     0,    94,     0,     6,    82,    83,    84,
      96,    97,    98,    99,    44,     0,     0,     0,     0,    10,
      87,     0,     0,     0,    88,     0,     0,     0,     0,    89,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     0,     1,    23,     0,     0,     0,     0,
       0,     0,     0,     2,     0,    94,    78,     0,   351,     0,
       0,    96,    97,    98,    99,     0,     0,     6,    82,    83,
      84,     0,     0,     0,     0,    44,     0,     0,     0,     0,
      10,    87,     0,     0,     0,    88,     0,     0,     0,     0,
      89,     0,     0,     0,     0,     1,     0,    17,     0,    18,
      19,     0,     0,    21,     2,     0,    23,    78,     0,     0,
       0,     0,     0,     0,     0,     0,    94,  -217,     6,    82,
      83,    84,    96,    97,    98,    99,    44,     0,     0,     0,
       0,    10,    87,     0,     0,     0,    88,     0,     0,     0,
       0,    89,     0,     0,     0,     0,     1,     0,    17,     0,
      18,    19,     0,     0,    21,     2,     0,    23,    78,     0,
       0,     0,     0,     0,     0,     0,     0,   177,     0,     6,
      82,    83,    84,    96,    97,    98,    99,    44,     0,     0,
       0,     0,    10,    87,     0,     0,     0,    88,     0,     0,
       0,     0,    89,     0,     0,     0,     0,     1,     0,    17,
       0,    18,    19,     0,     0,    21,     2,     0,    23,     0,
       0,     3,   194,   195,   196,   197,   198,     0,    94,     5,
       6,     0,     0,     0,    96,    97,    98,    99,     0,     0,
       7,     8,     9,    10,     0,    11,     0,     0,     0,     0,
       0,    12,    13,     0,     0,     0,    14,    15,    16,   199,
      17,     0,    18,    19,   200,    20,    21,    22,     0,    23,
       0,     0,     0,     0,     0,     1,     0,     0,     0,     0,
     -92,     0,     0,     0,     2,   201,     0,     0,     0,     3,
     202,     0,   203,     0,     0,   204,     4,     5,     6,     0,
       0,     0,     0,     0,     0,     0,    44,     0,     7,     8,
       9,    10,     0,    11,     0,     0,     0,     0,     1,    12,
      13,     0,     0,     0,    14,    15,    16,     2,    17,     0,
      18,    19,     3,    20,    21,    22,     0,    23,     0,     4,
       5,     6,     0,     0,     0,     0,   346,     0,     0,     0,
       0,     7,     8,     9,    10,     0,    11,     0,     0,     0,
       0,     1,    12,    13,     0,     0,     0,    14,    15,    16,
       2,    17,     0,    18,    19,     3,    20,    21,    22,     0,
      23,     0,     4,     5,     6,     0,   260,     0,     0,     0,
       0,     0,     0,     0,     7,     8,     9,    10,     0,    11,
       0,     0,     0,    50,     1,    12,    13,     0,     0,     0,
      14,    15,    16,     2,    17,     0,    18,    19,     3,    20,
      21,    22,     0,    23,     0,     4,     5,     6,     0,   262,
       0,     0,     0,     0,     0,     0,     0,     7,     8,     9,
      10,     0,    11,     0,     0,     0,     0,     1,    12,    13,
       0,     0,     0,    14,    15,    16,     2,    17,     0,    18,
      19,     3,    20,    21,    22,     0,    23,     0,     4,     5,
       6,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       7,     8,     9,    10,     0,    11,     0,     0,     0,     0,
       1,    12,    13,     0,     0,     0,    14,    15,    16,     2,
      17,     0,    18,    19,     3,    20,    21,    22,     0,    23,
       0,     0,     5,     6,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     7,     8,     9,    10,     0,    11,     0,
       0,     0,     0,     1,    12,    13,     0,     0,     0,    14,
      15,    16,     2,    17,     0,    18,    19,     3,    20,    21,
      22,     0,    23,     0,     0,     5,     6,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     7,     8,     9,    10,
       0,    11,     0,     0,     0,     0,     0,    12,    13,     0,
       0,     0,    14,    15,    16,     0,    17,     0,    18,    19,
       0,     0,    21,    22,     0,    23
};

static const yytype_int16 yycheck[] =
{
      40,   125,    17,     0,    19,   139,   130,     0,   125,   182,
      40,   244,    27,   154,    94,    27,    13,   133,   205,   206,
     207,    81,    44,    20,     0,    42,    20,    24,    66,    59,
      47,    24,    13,    29,    31,    32,    33,    34,    35,    20,
      32,    81,    77,    40,    40,    17,    70,    19,    24,    43,
      31,    32,    33,    34,    35,    27,    73,    32,    75,    32,
      30,    78,    59,    32,    66,    67,    32,    89,    60,    14,
     130,    41,    32,    48,    66,    71,    72,    74,    59,    76,
      71,    74,   269,    76,    66,   125,   101,    60,    67,   322,
     130,    60,   132,   133,    60,    74,    14,    94,    66,   139,
      60,    68,   132,   133,    67,    67,    69,    32,    67,   139,
      77,   344,    74,    94,   230,    74,    67,    88,    89,   212,
     213,   214,   215,    74,    73,    96,    97,    98,    99,   101,
     145,    73,   147,    73,    76,   132,   133,   152,    79,    80,
     313,   156,   139,    70,   156,    88,    73,   162,    75,    73,
      80,   164,    73,   326,   167,    83,    84,    85,   208,   209,
      90,   210,   211,    86,    94,   216,   217,   164,    37,    38,
     167,   164,    87,   145,   167,   147,     3,    89,   258,    66,
     314,    14,   323,    14,   156,    74,   310,    67,    32,   204,
     230,    66,    64,   310,    68,    66,    74,   338,    21,    66,
     230,    67,    75,    73,   328,    68,    74,    68,    15,    74,
      38,   328,    76,    73,    67,    74,    23,    67,   148,   234,
      76,    70,    74,    66,   239,   255,   360,    34,    35,    36,
      76,    76,    39,   230,    74,    74,    66,    74,    45,    46,
      53,    66,    24,    50,    51,    52,   176,   177,   372,   234,
     147,    29,   182,    29,    61,   372,    29,    29,   255,    29,
      19,   258,   234,   193,   194,   195,   196,   197,   198,    38,
     310,   201,   202,   203,   314,     1,    76,   258,   323,   218,
     230,   255,   239,   219,    10,   220,   360,    13,   328,   319,
     221,   132,    -1,   223,   152,    -1,   222,    -1,    24,    25,
      26,    27,    -1,    -1,   319,   320,    32,    -1,    -1,    -1,
      -1,    37,    38,    -1,   244,    -1,    42,    -1,    -1,    -1,
     360,    47,   319,    -1,    -1,    -1,   319,    -1,    54,    -1,
      56,    57,   372,   348,    60,    -1,    -1,    63,    -1,    -1,
     270,    -1,   272,    69,    -1,    -1,    -1,    73,    -1,    -1,
      -1,    77,    -1,    79,    80,    81,    82,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,   313,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,   322,    -1,    -1,     1,   326,    -1,    -1,    -1,
      -1,    -1,    -1,   333,    10,    11,   336,    13,    -1,    15,
      16,    -1,    18,    19,   344,    -1,    22,    23,    24,    25,
      26,    27,    28,    -1,    -1,    -1,    32,    33,    34,    35,
      36,    37,    38,    39,    -1,    -1,    42,    -1,    -1,    45,
      46,    47,    -1,    49,    50,    51,    52,    -1,    54,    -1,
      56,    57,    -1,    59,    60,    61,    -1,    63,    64,    -1,
      66,    -1,    -1,    69,    -1,    -1,    -1,    73,     1,    75,
      -1,    77,    -1,    79,    80,    81,    82,    10,    11,    -1,
      13,    -1,    15,    16,    -1,    18,    19,    -1,    -1,    22,
      23,    24,    25,    26,    27,    28,    -1,    -1,    -1,    32,
      33,    34,    35,    36,    37,    38,    39,    -1,    -1,    42,
      -1,    -1,    45,    46,    47,    -1,    49,    50,    51,    52,
      -1,    54,    -1,    56,    57,    -1,    59,    60,    61,    -1,
      63,    64,    -1,    66,    -1,    -1,    69,    -1,    -1,    -1,
      73,     1,    75,    -1,    77,    -1,    79,    80,    81,    82,
      10,    11,    -1,    13,    -1,    15,    16,    -1,    18,    19,
      -1,    -1,    22,    23,    24,    25,    26,    27,    28,    -1,
      -1,    -1,    32,    33,    34,    35,    36,    37,    38,    39,
      -1,    -1,    42,    -1,    -1,    45,    46,    47,    -1,    49,
      50,    51,    52,    -1,    54,    -1,    56,    57,    -1,    59,
      60,    61,     1,    63,    64,    -1,    66,    -1,    -1,    69,
      -1,    10,    -1,    73,    13,    75,    15,    77,    -1,    79,
      80,    81,    82,    -1,    23,    24,    25,    26,    27,    -1,
      -1,    -1,    -1,    32,    -1,    34,    35,    36,    37,    38,
      39,    -1,    -1,    42,    -1,    -1,    45,    46,    47,    -1,
      -1,    50,    51,    52,    -1,    54,    -1,    56,    57,    -1,
      59,    60,    61,     1,    63,    -1,    -1,    66,    -1,    -1,
      -1,    -1,    10,    -1,    73,    13,    -1,    15,    -1,    -1,
      79,    80,    81,    82,    -1,    23,    24,    25,    26,    27,
      -1,    -1,    -1,    -1,    32,    -1,    34,    35,    36,    37,
      38,    39,    -1,    -1,    42,    -1,    -1,    45,    46,    47,
      -1,    -1,    50,    51,    52,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,    61,    -1,    63,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    73,     1,    -1,    -1,    -1,
      -1,    79,    80,    81,    82,    10,    11,    -1,    13,    -1,
      -1,    16,    -1,    18,    19,    -1,    -1,    -1,    -1,    24,
      25,    26,    27,    28,    -1,    -1,    -1,    32,    33,    -1,
      -1,    -1,    37,    38,    -1,    -1,    -1,    42,    -1,    -1,
      -1,    -1,    47,    -1,    49,    -1,    -1,    -1,    -1,    54,
      -1,    56,    57,    -1,    -1,    60,    -1,     1,    63,    64,
      -1,    66,    -1,    -1,    -1,    -1,    10,    -1,    73,    13,
      75,    -1,    77,    -1,    79,    80,    81,    82,    -1,    -1,
      24,    25,    26,    27,    -1,    -1,    -1,    -1,    32,    -1,
      -1,    -1,    -1,    37,    38,    -1,    -1,    -1,    42,    -1,
      -1,    -1,    -1,    47,    -1,    -1,    -1,    -1,     1,    -1,
      54,    -1,    56,    57,    -1,    -1,    60,    10,    -1,    63,
      13,    -1,    66,    -1,    -1,    -1,    -1,    -1,    -1,    73,
      -1,    24,    25,    26,    27,    79,    80,    81,    82,    32,
      -1,    -1,    -1,    -1,    37,    38,    -1,    -1,    -1,    42,
      -1,    -1,    -1,    -1,    47,    -1,    -1,    -1,    -1,     1,
      -1,    54,    -1,    56,    57,    -1,    -1,    60,    10,    -1,
      63,    13,    -1,    66,    -1,    -1,    -1,    -1,    -1,    -1,
      73,    -1,    24,    25,    26,    27,    79,    80,    81,    82,
      32,    -1,    -1,    -1,    -1,    37,    38,    -1,    -1,    -1,
      42,    -1,    -1,    -1,    -1,    47,    -1,    -1,    -1,    -1,
      -1,    -1,    54,    -1,    56,    57,    -1,    -1,    60,    -1,
       1,    63,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    10,
      -1,    73,    13,    -1,    -1,    77,    -1,    79,    80,    81,
      82,    -1,    -1,    24,    25,    26,    27,    -1,    -1,    -1,
      -1,    32,    -1,    -1,    -1,    -1,    37,    38,    -1,    -1,
      -1,    42,    -1,    -1,    -1,    -1,    47,    -1,    -1,    -1,
      -1,    -1,    -1,    54,    -1,    56,    57,    -1,    -1,    60,
      -1,     1,    63,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      10,    -1,    73,    13,    -1,    76,    -1,    -1,    79,    80,
      81,    82,    -1,    -1,    24,    25,    26,    27,    -1,    -1,
      -1,    -1,    32,    -1,    -1,    -1,    -1,    37,    38,    -1,
      -1,    -1,    42,    -1,    -1,    -1,    -1,    47,    -1,    -1,
      -1,    -1,     1,    -1,    54,    -1,    56,    57,    -1,    -1,
      60,    10,    -1,    63,    13,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    73,    74,    24,    25,    26,    27,    79,
      80,    81,    82,    32,    -1,    -1,    -1,    -1,    37,    38,
      -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,    47,    -1,
      -1,    -1,    -1,     1,    -1,    54,    -1,    56,    57,    -1,
      -1,    60,    10,    -1,    63,    13,    -1,    66,    -1,    -1,
      -1,    -1,    -1,    -1,    73,    -1,    24,    25,    26,    27,
      79,    80,    81,    82,    32,    -1,    -1,    -1,    -1,    37,
      38,    -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,    47,
      -1,    -1,    -1,    -1,    -1,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,    -1,     1,    63,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    10,    -1,    73,    13,    -1,    76,    -1,
      -1,    79,    80,    81,    82,    -1,    -1,    24,    25,    26,
      27,    -1,    -1,    -1,    -1,    32,    -1,    -1,    -1,    -1,
      37,    38,    -1,    -1,    -1,    42,    -1,    -1,    -1,    -1,
      47,    -1,    -1,    -1,    -1,     1,    -1,    54,    -1,    56,
      57,    -1,    -1,    60,    10,    -1,    63,    13,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    73,    74,    24,    25,
      26,    27,    79,    80,    81,    82,    32,    -1,    -1,    -1,
      -1,    37,    38,    -1,    -1,    -1,    42,    -1,    -1,    -1,
      -1,    47,    -1,    -1,    -1,    -1,     1,    -1,    54,    -1,
      56,    57,    -1,    -1,    60,    10,    -1,    63,    13,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    73,    -1,    24,
      25,    26,    27,    79,    80,    81,    82,    32,    -1,    -1,
      -1,    -1,    37,    38,    -1,    -1,    -1,    42,    -1,    -1,
      -1,    -1,    47,    -1,    -1,    -1,    -1,     1,    -1,    54,
      -1,    56,    57,    -1,    -1,    60,    10,    -1,    63,    -1,
      -1,    15,     5,     6,     7,     8,     9,    -1,    73,    23,
      24,    -1,    -1,    -1,    79,    80,    81,    82,    -1,    -1,
      34,    35,    36,    37,    -1,    39,    -1,    -1,    -1,    -1,
      -1,    45,    46,    -1,    -1,    -1,    50,    51,    52,    42,
      54,    -1,    56,    57,    47,    59,    60,    61,    -1,    63,
      -1,    -1,    -1,    -1,    -1,     1,    -1,    -1,    -1,    -1,
      74,    -1,    -1,    -1,    10,    68,    -1,    -1,    -1,    15,
      73,    -1,    75,    -1,    -1,    78,    22,    23,    24,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    32,    -1,    34,    35,
      36,    37,    -1,    39,    -1,    -1,    -1,    -1,     1,    45,
      46,    -1,    -1,    -1,    50,    51,    52,    10,    54,    -1,
      56,    57,    15,    59,    60,    61,    -1,    63,    -1,    22,
      23,    24,    -1,    -1,    -1,    -1,    72,    -1,    -1,    -1,
      -1,    34,    35,    36,    37,    -1,    39,    -1,    -1,    -1,
      -1,     1,    45,    46,    -1,    -1,    -1,    50,    51,    52,
      10,    54,    -1,    56,    57,    15,    59,    60,    61,    -1,
      63,    -1,    22,    23,    24,    -1,    69,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    34,    35,    36,    37,    -1,    39,
      -1,    -1,    -1,     0,     1,    45,    46,    -1,    -1,    -1,
      50,    51,    52,    10,    54,    -1,    56,    57,    15,    59,
      60,    61,    -1,    63,    -1,    22,    23,    24,    -1,    69,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    34,    35,    36,
      37,    -1,    39,    -1,    -1,    -1,    -1,     1,    45,    46,
      -1,    -1,    -1,    50,    51,    52,    10,    54,    -1,    56,
      57,    15,    59,    60,    61,    -1,    63,    -1,    22,    23,
      24,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      34,    35,    36,    37,    -1,    39,    -1,    -1,    -1,    -1,
       1,    45,    46,    -1,    -1,    -1,    50,    51,    52,    10,
      54,    -1,    56,    57,    15,    59,    60,    61,    -1,    63,
      -1,    -1,    23,    24,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    34,    35,    36,    37,    -1,    39,    -1,
      -1,    -1,    -1,     1,    45,    46,    -1,    -1,    -1,    50,
      51,    52,    10,    54,    -1,    56,    57,    15,    59,    60,
      61,    -1,    63,    -1,    -1,    23,    24,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    34,    35,    36,    37,
      -1,    39,    -1,    -1,    -1,    -1,    -1,    45,    46,    -1,
      -1,    -1,    50,    51,    52,    -1,    54,    -1,    56,    57,
      -1,    -1,    60,    61,    -1,    63
};

/* YYSTOS[STATE-NUM] -- The symbol kind of the accessing symbol of
   state STATE-NUM.  */
static const yytype_uint8 yystos[] =
{
       0,     1,    10,    15,    22,    23,    24,    34,    35,    36,
      37,    39,    45,    46,    50,    51,    52,    54,    56,    57,
      59,    60,    61,    63,    91,    92,    93,    95,    96,    97,
     100,   101,   102,   103,   104,   105,   106,   108,   110,   152,
     153,   182,    66,    96,    32,   109,   182,   184,   109,    96,
       0,    92,    60,    66,    98,    99,   117,   118,   119,   121,
     182,   184,    46,   101,   102,   103,   104,   105,    96,    96,
      96,    96,    96,    77,   107,   164,   107,    11,    13,    16,
      18,    19,    25,    26,    27,    28,    33,    38,    42,    47,
      49,    64,    66,    69,    73,    75,    79,    80,    81,    82,
      93,    95,   100,   129,   130,   131,   132,   137,   138,   139,
     140,   141,   142,   143,   144,   145,   146,   147,   148,   149,
     150,   151,   154,   155,   156,   157,   158,   159,   160,   161,
     162,   163,   164,   166,   167,   168,   169,   170,   171,   172,
     178,   180,   183,   184,   185,    70,    66,    67,    68,    77,
      71,   113,    70,    73,    75,    94,    95,    96,   123,   124,
     125,   126,    14,    93,   111,   112,   152,   111,    66,    66,
      66,   100,   132,   151,   154,    73,    73,    73,   137,   137,
      66,   151,    73,    94,    96,   135,   151,    32,   137,   137,
     137,   137,   117,    73,     5,     6,     7,     8,     9,    42,
      47,    68,    73,    75,    78,    83,    84,    85,    79,    80,
      30,    41,    29,    40,    71,    72,    20,    43,    86,    87,
      88,     3,    44,    89,   155,   156,   154,   155,    69,   165,
     166,    69,   167,    66,    95,   169,   173,   175,   176,    14,
     181,   182,   184,    99,    77,   127,   151,   114,    48,   181,
      76,   120,   149,   117,   122,    67,    74,    74,    67,   184,
      69,   112,    69,    66,    64,   151,   174,    66,   174,    74,
      67,    74,    67,    74,    73,    76,   136,   151,   151,   151,
     151,   151,   151,   151,   133,   134,   151,   151,    60,   179,
     184,   138,   138,   138,   139,   139,   140,   140,   141,   141,
     141,   141,   142,   142,   143,   144,   145,   146,   147,   151,
      21,   165,    98,    66,    67,   130,   184,   127,   128,   115,
      73,    76,    68,    75,   124,    94,    73,    74,    74,   138,
     151,   151,    38,    67,    74,    74,    67,    76,    70,   155,
     156,   174,   177,   169,    67,    69,    72,    93,   184,   184,
     127,    76,   120,   174,   155,   156,    74,   151,   151,   149,
      66,    69,   127,   184,    74,    76,    74,    76,   175,    68,
     116,    66,    74,    53,    66,   155,   156
};

/* YYR1[RULE-NUM] -- Symbol kind of the left-hand side of rule RULE-NUM.  */
static const yytype_uint8 yyr1[] =
{
       0,    90,    91,    91,    92,    92,    93,    93,    93,    94,
      95,    95,    96,    96,    96,    96,    96,    96,    96,    97,
      97,    97,    97,    97,    97,    97,    98,    98,    99,    99,
     100,   100,   100,   100,   100,   100,   100,   100,   101,   101,
     101,   102,   103,   103,   104,   104,   105,   105,   105,   106,
     106,   106,   107,   108,   108,   108,   108,   109,   109,   110,
     111,   111,   112,   112,   114,   113,   115,   115,   115,   116,
     116,   117,   117,   118,   118,   118,   119,   119,   119,   119,
     119,   119,   119,   120,   121,   122,   122,   122,   123,   123,
     124,   124,   125,   125,   126,   126,   127,   127,   127,   128,
     128,   129,   129,   130,   131,   131,   131,   131,   131,   132,
     132,   132,   132,   132,   132,   133,   133,   134,   134,   135,
     135,   136,   136,   137,   137,   137,   137,   137,   137,   137,
     138,   138,   139,   139,   139,   139,   140,   140,   140,   141,
     141,   141,   142,   142,   142,   142,   142,   143,   143,   143,
     144,   144,   145,   145,   146,   146,   147,   147,   148,   148,
     149,   149,   150,   151,   152,   152,   153,   154,   154,   155,
     155,   155,   155,   155,   155,   155,   155,   156,   156,   156,
     157,   157,   158,   158,   159,   159,   160,   161,   161,   162,
     163,   163,   164,   165,   166,   166,   167,   167,   168,   168,
     169,   169,   169,   169,   169,   169,   169,   170,   170,   170,
     171,   171,   172,   173,   173,   174,   175,   175,   176,   176,
     177,   177,   178,   178,   179,   179,   180,   181,   182,   183,
     184,   185,   185,   185,   185,   185
};

/* YYR2[RULE-NUM] -- Number of symbols on the right-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr2[] =
{
       0,     2,     1,     2,     1,     1,     2,     3,     2,     2,
       1,     2,     1,     2,     2,     2,     2,     2,     2,     1,
       2,     2,     2,     2,     2,     2,     1,     3,     1,     3,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     4,
       4,     1,     1,     2,     4,     4,     2,     1,     1,     1,
       1,     2,     1,     1,     0,     4,     0,     2,     5,     0,
       2,     1,     2,     1,     3,     6,     1,     1,     3,     4,
       3,     3,     3,     1,     2,     0,     4,     3,     1,     3,
       2,     4,     0,     1,     1,     3,     1,     3,     4,     1,
       3,     1,     3,     1,     1,     1,     3,     3,     4,     1,
       2,     2,     3,     4,     4,     0,     1,     1,     3,     3,
       3,     1,     3,     1,     2,     2,     2,     2,     2,     2,
       1,     4,     1,     3,     3,     3,     1,     3,     3,     1,
       3,     3,     1,     3,     3,     3,     3,     1,     3,     3,
       1,     3,     1,     3,     1,     3,     1,     3,     1,     3,
       1,     5,     1,     1,     3,     2,     3,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     2,     1,     1,     2,
       3,     6,     2,     3,     2,     2,     4,     2,     4,     4,
       3,     2,     1,     1,     1,     2,     1,     1,     2,     1,
       3,     1,     3,     3,     3,     3,     3,     5,     7,     8,
       5,     8,     2,     1,     2,     1,     1,     0,     1,     3,
       1,     0,     3,     2,     1,     1,     1,     1,     1,     1,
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
#line 263 "parser.y"
                              { (yyval.dummy) = GlobalInitStatements(CurrentScope, (yyvsp[0].sc_stmt)); }
#line 1876 "parser.c"
    break;

  case 6: /* declaration: declaration_specifiers ';'  */
#line 268 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 1882 "parser.c"
    break;

  case 7: /* declaration: declaration_specifiers init_declarator_list ';'  */
#line 270 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[-1].sc_stmt); }
#line 1888 "parser.c"
    break;

  case 8: /* declaration: ERROR_SY ';'  */
#line 272 "parser.y"
                              { RecordErrorPos(Cg->tokenLoc); (yyval.sc_stmt) = NULL; }
#line 1894 "parser.c"
    break;

  case 9: /* abstract_declaration: abstract_declaration_specifiers abstract_declarator  */
#line 276 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[0].sc_decl); }
#line 1900 "parser.c"
    break;

  case 10: /* declaration_specifiers: abstract_declaration_specifiers  */
#line 283 "parser.y"
                              { (yyval.sc_type) = (yyvsp[0].sc_type); }
#line 1906 "parser.c"
    break;

  case 11: /* declaration_specifiers: TYPEDEF_SY abstract_declaration_specifiers  */
#line 285 "parser.y"
                              { SetTypeMisc(Cg->tokenLoc, &CurrentDeclTypeSpecs, TYPE_MISC_TYPEDEF); (yyval.sc_type) = (yyvsp[0].sc_type); }
#line 1912 "parser.c"
    break;

  case 12: /* abstract_declaration_specifiers: abstract_declaration_specifiers2  */
#line 290 "parser.y"
                              { (yyval.sc_type) = (yyvsp[0].sc_type); }
#line 1918 "parser.c"
    break;

  case 13: /* abstract_declaration_specifiers: type_qualifier abstract_declaration_specifiers  */
#line 292 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1924 "parser.c"
    break;

  case 14: /* abstract_declaration_specifiers: storage_class abstract_declaration_specifiers  */
#line 294 "parser.y"
                              { SetStorageClass(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1930 "parser.c"
    break;

  case 15: /* abstract_declaration_specifiers: type_domain abstract_declaration_specifiers  */
#line 296 "parser.y"
                              { SetTypeDomain(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1936 "parser.c"
    break;

  case 16: /* abstract_declaration_specifiers: in_out abstract_declaration_specifiers  */
#line 298 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1942 "parser.c"
    break;

  case 17: /* abstract_declaration_specifiers: function_specifier abstract_declaration_specifiers  */
#line 300 "parser.y"
                              { SetTypeMisc(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1948 "parser.c"
    break;

  case 18: /* abstract_declaration_specifiers: PACKED_SY abstract_declaration_specifiers  */
#line 302 "parser.y"
                              { SetTypePacked(Cg->tokenLoc, &CurrentDeclTypeSpecs); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1954 "parser.c"
    break;

  case 19: /* abstract_declaration_specifiers2: type_specifier  */
#line 307 "parser.y"
                              { (yyval.sc_type) = *SetDType(&CurrentDeclTypeSpecs, (yyvsp[0].sc_ptype)); }
#line 1960 "parser.c"
    break;

  case 20: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 type_qualifier  */
#line 309 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1966 "parser.c"
    break;

  case 21: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 storage_class  */
#line 311 "parser.y"
                              { SetStorageClass(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1972 "parser.c"
    break;

  case 22: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 type_domain  */
#line 313 "parser.y"
                              { SetTypeDomain(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1978 "parser.c"
    break;

  case 23: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 in_out  */
#line 315 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1984 "parser.c"
    break;

  case 24: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 function_specifier  */
#line 317 "parser.y"
                              { SetTypeMisc(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1990 "parser.c"
    break;

  case 25: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 PACKED_SY  */
#line 319 "parser.y"
                              { SetTypePacked(Cg->tokenLoc, &CurrentDeclTypeSpecs); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1996 "parser.c"
    break;

  case 26: /* init_declarator_list: init_declarator  */
#line 323 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2002 "parser.c"
    break;

  case 27: /* init_declarator_list: init_declarator_list ',' init_declarator  */
#line 325 "parser.y"
                              { (yyval.sc_stmt) = AddStmt((yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2008 "parser.c"
    break;

  case 28: /* init_declarator: declarator  */
#line 329 "parser.y"
                              { (yyval.sc_stmt) = Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_decl), NULL); }
#line 2014 "parser.c"
    break;

  case 29: /* init_declarator: declarator '=' initializer  */
#line 331 "parser.y"
                              { (yyval.sc_stmt) = Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[0].sc_expr)); }
#line 2020 "parser.c"
    break;

  case 30: /* type_specifier: INT_SY  */
#line 339 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, INT_SY); }
#line 2026 "parser.c"
    break;

  case 31: /* type_specifier: FLOAT_SY  */
#line 341 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, FLOAT_SY); }
#line 2032 "parser.c"
    break;

  case 32: /* type_specifier: VOID_SY  */
#line 343 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, VOID_SY); }
#line 2038 "parser.c"
    break;

  case 33: /* type_specifier: BOOLEAN_SY  */
#line 345 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, BOOLEAN_SY); }
#line 2044 "parser.c"
    break;

  case 34: /* type_specifier: TEXOBJ_SY  */
#line 347 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, TEXOBJ_SY); }
#line 2050 "parser.c"
    break;

  case 35: /* type_specifier: struct_or_connector_specifier  */
#line 349 "parser.y"
                              { (yyval.sc_ptype) = (yyvsp[0].sc_ptype); }
#line 2056 "parser.c"
    break;

  case 36: /* type_specifier: type_identifier  */
#line 351 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, (yyvsp[0].sc_ident)); }
#line 2062 "parser.c"
    break;

  case 37: /* type_specifier: error  */
#line 353 "parser.y"
                              { 
                                SemanticParseError(Cg->tokenLoc, ERROR_S_TYPE_NAME_EXPECTED,
                                                   GetAtomString(atable, Cg->mostRecentToken /* yychar */));
                                (yyval.sc_ptype) = UndefinedType;
                              }
#line 2072 "parser.c"
    break;

  case 38: /* type_qualifier: CONST_SY  */
#line 365 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_CONST; }
#line 2078 "parser.c"
    break;

  case 39: /* type_qualifier: ROW_MAJOR_SY  */
#line 367 "parser.y"
                              { (yyval.sc_int) = 0; }
#line 2084 "parser.c"
    break;

  case 40: /* type_qualifier: COLUMN_MAJOR_SY  */
#line 369 "parser.y"
                              { SemanticError(Cg->tokenLoc, ERROR___COLUMN_MAJOR); (yyval.sc_int) = 0; }
#line 2090 "parser.c"
    break;

  case 41: /* type_domain: UNIFORM_SY  */
#line 377 "parser.y"
                              { (yyval.sc_int) = TYPE_DOMAIN_UNIFORM; }
#line 2096 "parser.c"
    break;

  case 42: /* storage_class: STATIC_SY  */
#line 385 "parser.y"
                              { (yyval.sc_int) = (int) SC_STATIC; }
#line 2102 "parser.c"
    break;

  case 43: /* storage_class: EXTERN_SY  */
#line 387 "parser.y"
                              { (yyval.sc_int) = (int) SC_EXTERN; }
#line 2108 "parser.c"
    break;

  case 44: /* function_specifier: INLINE_SY  */
#line 395 "parser.y"
                              { (yyval.sc_int) = TYPE_MISC_INLINE; }
#line 2114 "parser.c"
    break;

  case 45: /* function_specifier: INTERNAL_SY  */
#line 397 "parser.y"
                              { (yyval.sc_int) = TYPE_MISC_INTERNAL; }
#line 2120 "parser.c"
    break;

  case 46: /* in_out: IN_SY  */
#line 405 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_IN; }
#line 2126 "parser.c"
    break;

  case 47: /* in_out: OUT_SY  */
#line 407 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_OUT; }
#line 2132 "parser.c"
    break;

  case 48: /* in_out: INOUT_SY  */
#line 409 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_INOUT; }
#line 2138 "parser.c"
    break;

  case 49: /* struct_or_connector_specifier: struct_or_connector_header struct_compound_header struct_declaration_list '}'  */
#line 418 "parser.y"
                              { (yyval.sc_ptype) = SetStructMembers(Cg->tokenLoc, (yyvsp[-3].sc_ptype), PopScope()); CheckImplements(Cg->tokenLoc, (yyval.sc_ptype)); }
#line 2144 "parser.c"
    break;

  case 50: /* struct_or_connector_specifier: untagged_struct_header struct_compound_header struct_declaration_list '}'  */
#line 420 "parser.y"
                              { (yyval.sc_ptype) = SetStructMembers(Cg->tokenLoc, (yyvsp[-3].sc_ptype), PopScope()); }
#line 2150 "parser.c"
    break;

  case 51: /* struct_or_connector_specifier: struct_or_connector_header  */
#line 422 "parser.y"
                              { (yyval.sc_ptype) = (yyvsp[0].sc_ptype); }
#line 2156 "parser.c"
    break;

  case 52: /* struct_compound_header: compound_header  */
#line 426 "parser.y"
                              { /* $0: the struct's header; its members are known (to its methods) at once */
                                CurrentScope->IsStructScope = 1;
                                CurrentScope->structType = (yyvsp[-1].sc_ptype);
                                if ((yyvsp[-1].sc_ptype) && IsCategory((yyvsp[-1].sc_ptype), TYPE_CATEGORY_STRUCT) && !(yyvsp[-1].sc_ptype)->str.members)
                                    (yyvsp[-1].sc_ptype)->str.members = CurrentScope;
                                (yyval.dummy) = (yyvsp[0].dummy); }
#line 2167 "parser.c"
    break;

  case 53: /* struct_or_connector_header: STRUCT_SY struct_identifier  */
#line 436 "parser.y"
                              { (yyval.sc_ptype) = StructHeader(Cg->tokenLoc, CurrentScope, 0, (yyvsp[0].sc_ident)); }
#line 2173 "parser.c"
    break;

  case 54: /* struct_or_connector_header: STRUCT_SY struct_identifier ':' semantics_identifier  */
#line 438 "parser.y"
                              { (yyval.sc_ptype) = StructHeader(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_ident), (yyvsp[-2].sc_ident)); }
#line 2179 "parser.c"
    break;

  case 55: /* struct_or_connector_header: STRUCT_SY struct_identifier ':' type_identifier  */
#line 440 "parser.y"
                              { (yyval.sc_ptype) = ImplementsHeader(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_ident), (yyvsp[-2].sc_ident)); }
#line 2185 "parser.c"
    break;

  case 56: /* struct_or_connector_header: INTERFACE_SY struct_identifier  */
#line 442 "parser.y"
                              { (yyval.sc_ptype) = InterfaceHeader(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_ident)); }
#line 2191 "parser.c"
    break;

  case 59: /* untagged_struct_header: STRUCT_SY  */
#line 450 "parser.y"
                              { (yyval.sc_ptype) = StructHeader(Cg->tokenLoc, CurrentScope, 0, 0); }
#line 2197 "parser.c"
    break;

  case 62: /* struct_declaration: declaration  */
#line 458 "parser.y"
                            { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2203 "parser.c"
    break;

  case 63: /* struct_declaration: function_definition  */
#line 460 "parser.y"
                            { EndMethodDefinition(); (yyval.sc_stmt) = NULL; }
#line 2209 "parser.c"
    break;

  case 64: /* $@1: %empty  */
#line 478 "parser.y"
                              { PushScope(NewScope()); }
#line 2215 "parser.c"
    break;

  case 65: /* annotation: '<' $@1 annotation_decl_list '>'  */
#line 479 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[-1].sc_stmt); PopScope(); }
#line 2221 "parser.c"
    break;

  case 66: /* annotation_decl_list: %empty  */
#line 483 "parser.y"
                              { (yyval.sc_stmt) = 0; }
#line 2227 "parser.c"
    break;

  case 68: /* annotation_decl_list: annotation_decl_list identifier identifier annotation_string ';'  */
#line 486 "parser.y"
                              { StringAnnotation(Cg->tokenLoc, (yyvsp[-3].sc_ident)); (yyval.sc_stmt) = (yyvsp[-4].sc_stmt); }
#line 2233 "parser.c"
    break;

  case 71: /* declarator: semantic_declarator  */
#line 498 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[0].sc_decl); }
#line 2239 "parser.c"
    break;

  case 72: /* declarator: semantic_declarator annotation  */
#line 500 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[-1].sc_decl); }
#line 2245 "parser.c"
    break;

  case 73: /* semantic_declarator: basic_declarator  */
#line 504 "parser.y"
                              { (yyval.sc_decl) = Declarator(Cg->tokenLoc, (yyvsp[0].sc_decl), 0); }
#line 2251 "parser.c"
    break;

  case 74: /* semantic_declarator: basic_declarator ':' semantics_identifier  */
#line 506 "parser.y"
                              { (yyval.sc_decl) = Declarator(Cg->tokenLoc, (yyvsp[-2].sc_decl), (yyvsp[0].sc_ident)); }
#line 2257 "parser.c"
    break;

  case 75: /* semantic_declarator: basic_declarator ':' REGISTER_SY '(' identifier ')'  */
#line 508 "parser.y"
                              { (yyval.sc_decl) = Declarator(Cg->tokenLoc, (yyvsp[-5].sc_decl), RegisterSemantic(Cg->tokenLoc, (yyvsp[-1].sc_ident))); }
#line 2263 "parser.c"
    break;

  case 76: /* basic_declarator: identifier  */
#line 512 "parser.y"
                              { (yyval.sc_decl) = NewDeclNode(Cg->tokenLoc, (yyvsp[0].sc_ident), &CurrentDeclTypeSpecs); }
#line 2269 "parser.c"
    break;

  case 77: /* basic_declarator: TYPEIDENT_SY  */
#line 514 "parser.y"
                              { (yyval.sc_decl) = NewDeclNode(Cg->tokenLoc, (yyvsp[0].sc_ident), &CurrentDeclTypeSpecs); }
#line 2275 "parser.c"
    break;

  case 78: /* basic_declarator: type_identifier COLONCOLON_SY identifier  */
#line 516 "parser.y"
                              { (yyval.sc_decl) = MethodDeclarator(Cg->tokenLoc, (yyvsp[-2].sc_ident), (yyvsp[0].sc_ident)); }
#line 2281 "parser.c"
    break;

  case 79: /* basic_declarator: basic_declarator '[' array_size ']'  */
#line 518 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-3].sc_decl), (yyvsp[-1].sc_int), 0); }
#line 2287 "parser.c"
    break;

  case 80: /* basic_declarator: basic_declarator '[' ']'  */
#line 520 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-2].sc_decl), 0 , 1); }
#line 2293 "parser.c"
    break;

  case 81: /* basic_declarator: function_decl_header parameter_list ')'  */
#line 522 "parser.y"
                              { (yyval.sc_decl) = SetFunTypeParams(CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[-1].sc_decl), (yyvsp[-1].sc_decl)); }
#line 2299 "parser.c"
    break;

  case 82: /* basic_declarator: function_decl_header abstract_parameter_list ')'  */
#line 524 "parser.y"
                              { (yyval.sc_decl) = SetFunTypeParams(CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[-1].sc_decl), NULL); }
#line 2305 "parser.c"
    break;

  case 83: /* array_size: conditional_expression  */
#line 528 "parser.y"
                              { (yyval.sc_int) = ArraySize(Cg->tokenLoc, (yyvsp[0].sc_expr)); }
#line 2311 "parser.c"
    break;

  case 84: /* function_decl_header: basic_declarator '('  */
#line 532 "parser.y"
                              { (yyval.sc_decl) = FunctionDeclHeader(&(yyvsp[-1].sc_decl)->loc, CurrentScope, (yyvsp[-1].sc_decl)); }
#line 2317 "parser.c"
    break;

  case 85: /* abstract_declarator: %empty  */
#line 536 "parser.y"
                              { (yyval.sc_decl) = NewDeclNode(Cg->tokenLoc, 0, &CurrentDeclTypeSpecs); }
#line 2323 "parser.c"
    break;

  case 86: /* abstract_declarator: abstract_declarator '[' array_size ']'  */
#line 538 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-3].sc_decl), (yyvsp[-1].sc_int), 0); }
#line 2329 "parser.c"
    break;

  case 87: /* abstract_declarator: abstract_declarator '[' ']'  */
#line 540 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-2].sc_decl), 0 , 1); }
#line 2335 "parser.c"
    break;

  case 88: /* parameter_list: parameter_declaration  */
#line 557 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[0].sc_decl); }
#line 2341 "parser.c"
    break;

  case 89: /* parameter_list: parameter_list ',' parameter_declaration  */
#line 559 "parser.y"
                              { (yyval.sc_decl) = AddDecl((yyvsp[-2].sc_decl), (yyvsp[0].sc_decl)); }
#line 2347 "parser.c"
    break;

  case 90: /* parameter_declaration: declaration_specifiers declarator  */
#line 563 "parser.y"
                              { (yyval.sc_decl) = Param_Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_decl), NULL); }
#line 2353 "parser.c"
    break;

  case 91: /* parameter_declaration: declaration_specifiers declarator '=' initializer  */
#line 565 "parser.y"
                              { (yyval.sc_decl) = Param_Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[0].sc_expr)); }
#line 2359 "parser.c"
    break;

  case 92: /* abstract_parameter_list: %empty  */
#line 569 "parser.y"
                              { (yyval.sc_decl) = NULL; }
#line 2365 "parser.c"
    break;

  case 94: /* non_empty_abstract_parameter_list: abstract_declaration  */
#line 574 "parser.y"
                              {
                                if (IsVoid(&(yyvsp[0].sc_decl)->type.type))
                                    CurrentScope->HasVoidParameter = 1;
                                (yyval.sc_decl) = (yyvsp[0].sc_decl);
                              }
#line 2375 "parser.c"
    break;

  case 95: /* non_empty_abstract_parameter_list: non_empty_abstract_parameter_list ',' abstract_declaration  */
#line 580 "parser.y"
                              {
                                if (CurrentScope->HasVoidParameter || IsVoid(&(yyvsp[-2].sc_decl)->type.type)) {
                                    SemanticError(Cg->tokenLoc, ERROR___VOID_NOT_ONLY_PARAM);
                                }
                                (yyval.sc_decl) = AddDecl((yyvsp[-2].sc_decl), (yyvsp[0].sc_decl));
                              }
#line 2386 "parser.c"
    break;

  case 96: /* initializer: expression  */
#line 593 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[0].sc_expr)); }
#line 2392 "parser.c"
    break;

  case 97: /* initializer: '{' initializer_list '}'  */
#line 595 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[-1].sc_expr)); }
#line 2398 "parser.c"
    break;

  case 98: /* initializer: '{' initializer_list ',' '}'  */
#line 597 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[-2].sc_expr)); }
#line 2404 "parser.c"
    break;

  case 99: /* initializer_list: initializer  */
#line 601 "parser.y"
                              { (yyval.sc_expr) = InitializerList(Cg->tokenLoc, (yyvsp[0].sc_expr), NULL); }
#line 2410 "parser.c"
    break;

  case 100: /* initializer_list: initializer_list ',' initializer  */
#line 603 "parser.y"
                              { (yyval.sc_expr) = InitializerList(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2416 "parser.c"
    break;

  case 101: /* variable: basic_variable  */
#line 615 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[0].sc_expr); }
#line 2422 "parser.c"
    break;

  case 102: /* variable: scope_identifier COLONCOLON_SY basic_variable  */
#line 617 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[0].sc_expr); }
#line 2428 "parser.c"
    break;

  case 103: /* basic_variable: variable_identifier  */
#line 621 "parser.y"
                              { (yyval.sc_expr) = BasicVariable(Cg->tokenLoc, (yyvsp[0].sc_ident)); }
#line 2434 "parser.c"
    break;

  case 106: /* primary_expression: '(' expression ')'  */
#line 631 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[-1].sc_expr); }
#line 2440 "parser.c"
    break;

  case 107: /* primary_expression: '(' comma_expression ')'  */
#line 633 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[-1].sc_expr); }
#line 2446 "parser.c"
    break;

  case 108: /* primary_expression: type_specifier '(' expression_list ')'  */
#line 635 "parser.y"
                              { (yyval.sc_expr) = NewVectorConstructor(Cg->tokenLoc, (yyvsp[-3].sc_ptype), (yyvsp[-1].sc_expr)); }
#line 2452 "parser.c"
    break;

  case 110: /* postfix_expression: postfix_expression PLUSPLUS_SY  */
#line 644 "parser.y"
                              { (yyval.sc_expr) = (expr *) NewUnopNode(POSTINC_OP, (yyvsp[-1].sc_expr)); }
#line 2458 "parser.c"
    break;

  case 111: /* postfix_expression: postfix_expression MINUSMINUS_SY  */
#line 646 "parser.y"
                              { (yyval.sc_expr) = (expr *) NewUnopNode(POSTDEC_OP, (yyvsp[-1].sc_expr)); }
#line 2464 "parser.c"
    break;

  case 112: /* postfix_expression: postfix_expression '.' member_identifier  */
#line 648 "parser.y"
                              { (yyval.sc_expr) = NewMemberSelectorOrSwizzleOrWriteMaskOperator(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_ident)); }
#line 2470 "parser.c"
    break;

  case 113: /* postfix_expression: postfix_expression '[' expression ']'  */
#line 650 "parser.y"
                              { (yyval.sc_expr) = NewIndexOperator(Cg->tokenLoc, (yyvsp[-3].sc_expr), (yyvsp[-1].sc_expr)); }
#line 2476 "parser.c"
    break;

  case 114: /* postfix_expression: postfix_expression '(' actual_argument_list ')'  */
#line 652 "parser.y"
                              { (yyval.sc_expr) = NewFunctionCallOperator(Cg->tokenLoc, (yyvsp[-3].sc_expr), (yyvsp[-1].sc_expr)); }
#line 2482 "parser.c"
    break;

  case 115: /* actual_argument_list: %empty  */
#line 656 "parser.y"
                                { (yyval.sc_expr) = NULL; }
#line 2488 "parser.c"
    break;

  case 117: /* non_empty_argument_list: expression  */
#line 661 "parser.y"
                              { (yyval.sc_expr) = ArgumentList(Cg->tokenLoc, NULL, (yyvsp[0].sc_expr)); }
#line 2494 "parser.c"
    break;

  case 118: /* non_empty_argument_list: non_empty_argument_list ',' expression  */
#line 663 "parser.y"
                              { (yyval.sc_expr) = ArgumentList(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2500 "parser.c"
    break;

  case 119: /* comma_expression: expression ',' expression  */
#line 668 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[0].sc_expr); }
#line 2506 "parser.c"
    break;

  case 120: /* comma_expression: comma_expression ',' expression  */
#line 670 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[0].sc_expr); }
#line 2512 "parser.c"
    break;

  case 121: /* expression_list: expression  */
#line 674 "parser.y"
                              { (yyval.sc_expr) = ExpressionList(Cg->tokenLoc, NULL, (yyvsp[0].sc_expr)); }
#line 2518 "parser.c"
    break;

  case 122: /* expression_list: expression_list ',' expression  */
#line 676 "parser.y"
                              { (yyval.sc_expr) = ExpressionList(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2524 "parser.c"
    break;

  case 124: /* unary_expression: PLUSPLUS_SY unary_expression  */
#line 685 "parser.y"
                              { (yyval.sc_expr) = (expr *) NewUnopNode(PREINC_OP, (yyvsp[0].sc_expr)); }
#line 2530 "parser.c"
    break;

  case 125: /* unary_expression: MINUSMINUS_SY unary_expression  */
#line 687 "parser.y"
                              { (yyval.sc_expr) = (expr *) NewUnopNode(PREDEC_OP, (yyvsp[0].sc_expr)); }
#line 2536 "parser.c"
    break;

  case 126: /* unary_expression: '+' unary_expression  */
#line 689 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, POS_OP, '+', (yyvsp[0].sc_expr), 0); }
#line 2542 "parser.c"
    break;

  case 127: /* unary_expression: '-' unary_expression  */
#line 691 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, NEG_OP, '-', (yyvsp[0].sc_expr), 0); }
#line 2548 "parser.c"
    break;

  case 128: /* unary_expression: '!' unary_expression  */
#line 693 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, BNOT_OP, '!', (yyvsp[0].sc_expr), 0); }
#line 2554 "parser.c"
    break;

  case 129: /* unary_expression: '~' unary_expression  */
#line 695 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, NOT_OP, '~', (yyvsp[0].sc_expr), 1); }
#line 2560 "parser.c"
    break;

  case 131: /* cast_expression: '(' abstract_declaration ')' cast_expression  */
#line 707 "parser.y"
                              { (yyval.sc_expr) = NewCastOperator(Cg->tokenLoc, (yyvsp[0].sc_expr), GetTypePointer(&(yyvsp[-2].sc_decl)->loc, &(yyvsp[-2].sc_decl)->type)); }
#line 2566 "parser.c"
    break;

  case 133: /* multiplicative_expression: multiplicative_expression '*' cast_expression  */
#line 716 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, MUL_OP, '*', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2572 "parser.c"
    break;

  case 134: /* multiplicative_expression: multiplicative_expression '/' cast_expression  */
#line 718 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, DIV_OP, '/', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2578 "parser.c"
    break;

  case 135: /* multiplicative_expression: multiplicative_expression '%' cast_expression  */
#line 720 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, MOD_OP, '%', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2584 "parser.c"
    break;

  case 137: /* additive_expression: additive_expression '+' multiplicative_expression  */
#line 729 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, ADD_OP, '+', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2590 "parser.c"
    break;

  case 138: /* additive_expression: additive_expression '-' multiplicative_expression  */
#line 731 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, SUB_OP, '-', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2596 "parser.c"
    break;

  case 140: /* shift_expression: shift_expression LL_SY additive_expression  */
#line 740 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, SHL_OP, LL_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2602 "parser.c"
    break;

  case 141: /* shift_expression: shift_expression GG_SY additive_expression  */
#line 742 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, SHR_OP, GG_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2608 "parser.c"
    break;

  case 143: /* relational_expression: relational_expression '<' shift_expression  */
#line 751 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, LT_OP, '<', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2614 "parser.c"
    break;

  case 144: /* relational_expression: relational_expression '>' shift_expression  */
#line 753 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, GT_OP, '>', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2620 "parser.c"
    break;

  case 145: /* relational_expression: relational_expression LE_SY shift_expression  */
#line 755 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, LE_OP, LE_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2626 "parser.c"
    break;

  case 146: /* relational_expression: relational_expression GE_SY shift_expression  */
#line 757 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, GE_OP, GE_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2632 "parser.c"
    break;

  case 148: /* equality_expression: equality_expression EQ_SY relational_expression  */
#line 766 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, EQ_OP, EQ_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2638 "parser.c"
    break;

  case 149: /* equality_expression: equality_expression NE_SY relational_expression  */
#line 768 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, NE_OP, NE_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2644 "parser.c"
    break;

  case 151: /* AND_expression: AND_expression '&' equality_expression  */
#line 777 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, AND_OP, '&', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2650 "parser.c"
    break;

  case 153: /* exclusive_OR_expression: exclusive_OR_expression '^' AND_expression  */
#line 786 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, XOR_OP, '^', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2656 "parser.c"
    break;

  case 155: /* inclusive_OR_expression: inclusive_OR_expression '|' exclusive_OR_expression  */
#line 795 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, OR_OP, '|', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2662 "parser.c"
    break;

  case 157: /* logical_AND_expression: logical_AND_expression AND_SY inclusive_OR_expression  */
#line 804 "parser.y"
                              { (yyval.sc_expr) = NewBinaryBooleanOperator(Cg->tokenLoc, BAND_OP, AND_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2668 "parser.c"
    break;

  case 159: /* logical_OR_expression: logical_OR_expression OR_SY logical_AND_expression  */
#line 813 "parser.y"
                              { (yyval.sc_expr) = NewBinaryBooleanOperator(Cg->tokenLoc, BOR_OP, OR_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2674 "parser.c"
    break;

  case 161: /* conditional_expression: conditional_test '?' expression ':' conditional_expression  */
#line 822 "parser.y"
                              { (yyval.sc_expr) = NewConditionalOperator(Cg->tokenLoc, (yyvsp[-4].sc_expr), (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2680 "parser.c"
    break;

  case 162: /* conditional_test: logical_OR_expression  */
#line 826 "parser.y"
                              {  (yyval.sc_expr) = CheckBooleanExpr(Cg->tokenLoc, (yyvsp[0].sc_expr), 1); }
#line 2686 "parser.c"
    break;

  case 164: /* function_definition: function_definition_header block_item_list '}'  */
#line 845 "parser.y"
                              { DefineFunction(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[-1].sc_stmt)); PopScope(); }
#line 2692 "parser.c"
    break;

  case 165: /* function_definition: function_definition_header '}'  */
#line 847 "parser.y"
                              { DefineFunction(Cg->tokenLoc, CurrentScope, (yyvsp[-1].sc_decl), NULL); PopScope(); }
#line 2698 "parser.c"
    break;

  case 166: /* function_definition_header: declaration_specifiers declarator '{'  */
#line 851 "parser.y"
                              { (yyval.sc_decl) = Function_Definition_Header(Cg->tokenLoc, (yyvsp[-1].sc_decl)); }
#line 2704 "parser.c"
    break;

  case 176: /* balanced_statement: statement_attribute balanced_statement  */
#line 870 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2710 "parser.c"
    break;

  case 179: /* dangling_statement: statement_attribute dangling_statement  */
#line 876 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2716 "parser.c"
    break;

  case 182: /* discard_statement: DISCARD_SY ';'  */
#line 889 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewDiscardStmt(Cg->tokenLoc, NULL); }
#line 2722 "parser.c"
    break;

  case 183: /* discard_statement: DISCARD_SY expression ';'  */
#line 891 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewDiscardStmt(Cg->tokenLoc, CheckBooleanExpr(Cg->tokenLoc, (yyvsp[-1].sc_expr), 1)); }
#line 2728 "parser.c"
    break;

  case 184: /* jump_statement: BREAK_SY ';'  */
#line 899 "parser.y"
                              { (yyval.sc_stmt) = NewJumpStmt(Cg->tokenLoc, BREAK_STMT); }
#line 2734 "parser.c"
    break;

  case 185: /* jump_statement: CONTINUE_SY ';'  */
#line 901 "parser.y"
                              { (yyval.sc_stmt) = NewJumpStmt(Cg->tokenLoc, CONTINUE_STMT); }
#line 2740 "parser.c"
    break;

  case 186: /* if_statement: if_header balanced_statement ELSE_SY balanced_statement  */
#line 909 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) SetThenElseStmts(Cg->tokenLoc, (yyvsp[-3].sc_stmt), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2746 "parser.c"
    break;

  case 187: /* dangling_if: if_header statement  */
#line 913 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) SetThenElseStmts(Cg->tokenLoc, (yyvsp[-1].sc_stmt), (yyvsp[0].sc_stmt), NULL); }
#line 2752 "parser.c"
    break;

  case 188: /* dangling_if: if_header balanced_statement ELSE_SY dangling_statement  */
#line 915 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) SetThenElseStmts(Cg->tokenLoc, (yyvsp[-3].sc_stmt), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2758 "parser.c"
    break;

  case 189: /* if_header: IF_SY '(' boolean_scalar_expression ')'  */
#line 919 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewIfStmt(Cg->tokenLoc, (yyvsp[-1].sc_expr), NULL, NULL); ; }
#line 2764 "parser.c"
    break;

  case 190: /* compound_statement: compound_header block_item_list compound_tail  */
#line 927 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewBlockStmt(Cg->tokenLoc, (yyvsp[-1].sc_stmt)); }
#line 2770 "parser.c"
    break;

  case 191: /* compound_statement: compound_header compound_tail  */
#line 929 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 2776 "parser.c"
    break;

  case 192: /* compound_header: '{'  */
#line 933 "parser.y"
                              { PushScope(NewScope()); CurrentScope->funindex = NextFunctionIndex; }
#line 2782 "parser.c"
    break;

  case 193: /* compound_tail: '}'  */
#line 937 "parser.y"
                              {
                                if (Cg->options.DumpParseTree)
                                    PrintScopeDeclarations();
                                PopScope();
                              }
#line 2792 "parser.c"
    break;

  case 195: /* block_item_list: block_item_list block_item  */
#line 946 "parser.y"
                              { (yyval.sc_stmt) = AddStmt((yyvsp[-1].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2798 "parser.c"
    break;

  case 197: /* block_item: statement  */
#line 951 "parser.y"
                              { (yyval.sc_stmt) = CheckStmt((yyvsp[0].sc_stmt)); }
#line 2804 "parser.c"
    break;

  case 199: /* expression_statement: ';'  */
#line 960 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 2810 "parser.c"
    break;

  case 200: /* expression_statement2: postfix_expression '=' expression  */
#line 964 "parser.y"
                              { (yyval.sc_stmt) = NewSimpleAssignmentStmt(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2816 "parser.c"
    break;

  case 201: /* expression_statement2: expression  */
#line 966 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewExprStmt(Cg->tokenLoc, (yyvsp[0].sc_expr)); }
#line 2822 "parser.c"
    break;

  case 202: /* expression_statement2: postfix_expression ASSIGNMINUS_SY expression  */
#line 968 "parser.y"
                              { (yyval.sc_stmt) = NewCompoundAssignmentStmt(Cg->tokenLoc, ASSIGNMINUS_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2828 "parser.c"
    break;

  case 203: /* expression_statement2: postfix_expression ASSIGNMOD_SY expression  */
#line 970 "parser.y"
                              { (yyval.sc_stmt) = NewCompoundAssignmentStmt(Cg->tokenLoc, ASSIGNMOD_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2834 "parser.c"
    break;

  case 204: /* expression_statement2: postfix_expression ASSIGNPLUS_SY expression  */
#line 972 "parser.y"
                              { (yyval.sc_stmt) = NewCompoundAssignmentStmt(Cg->tokenLoc, ASSIGNPLUS_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2840 "parser.c"
    break;

  case 205: /* expression_statement2: postfix_expression ASSIGNSLASH_SY expression  */
#line 974 "parser.y"
                              { (yyval.sc_stmt) = NewCompoundAssignmentStmt(Cg->tokenLoc, ASSIGNSLASH_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2846 "parser.c"
    break;

  case 206: /* expression_statement2: postfix_expression ASSIGNSTAR_SY expression  */
#line 976 "parser.y"
                              { (yyval.sc_stmt) = NewCompoundAssignmentStmt(Cg->tokenLoc, ASSIGNSTAR_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2852 "parser.c"
    break;

  case 207: /* iteration_statement: WHILE_SY '(' boolean_scalar_expression ')' balanced_statement  */
#line 984 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewWhileStmt(Cg->tokenLoc, WHILE_STMT, (yyvsp[-2].sc_expr), (yyvsp[0].sc_stmt)); }
#line 2858 "parser.c"
    break;

  case 208: /* iteration_statement: DO_SY statement WHILE_SY '(' boolean_scalar_expression ')' ';'  */
#line 986 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewWhileStmt(Cg->tokenLoc, DO_STMT, (yyvsp[-2].sc_expr), (yyvsp[-5].sc_stmt)); }
#line 2864 "parser.c"
    break;

  case 209: /* iteration_statement: for_header for_init_opt ';' boolean_expression_opt ';' for_expression_opt ')' balanced_statement  */
#line 988 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewForStmt(Cg->tokenLoc, (yyvsp[-6].sc_stmt), (yyvsp[-4].sc_expr), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); PopScope(); }
#line 2870 "parser.c"
    break;

  case 210: /* dangling_iteration: WHILE_SY '(' boolean_scalar_expression ')' dangling_statement  */
#line 992 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewWhileStmt(Cg->tokenLoc, WHILE_STMT, (yyvsp[-2].sc_expr), (yyvsp[0].sc_stmt)); }
#line 2876 "parser.c"
    break;

  case 211: /* dangling_iteration: for_header for_init_opt ';' boolean_expression_opt ';' for_expression_opt ')' dangling_statement  */
#line 994 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewForStmt(Cg->tokenLoc, (yyvsp[-6].sc_stmt), (yyvsp[-4].sc_expr), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); PopScope(); }
#line 2882 "parser.c"
    break;

  case 212: /* for_header: FOR_SY '('  */
#line 999 "parser.y"
                              { PushScope(NewScope()); CurrentScope->funindex = NextFunctionIndex; (yyval.dummy) = 0; }
#line 2888 "parser.c"
    break;

  case 214: /* for_init_opt: declaration_specifiers init_declarator_list  */
#line 1004 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2894 "parser.c"
    break;

  case 215: /* boolean_scalar_expression: expression  */
#line 1009 "parser.y"
                              {  (yyval.sc_expr) = CheckBooleanExpr(Cg->tokenLoc, (yyvsp[0].sc_expr), 0); }
#line 2900 "parser.c"
    break;

  case 217: /* for_expression_opt: %empty  */
#line 1014 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 2906 "parser.c"
    break;

  case 219: /* for_expression: for_expression ',' expression_statement2  */
#line 1019 "parser.y"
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
#line 2922 "parser.c"
    break;

  case 221: /* boolean_expression_opt: %empty  */
#line 1034 "parser.y"
                              { (yyval.sc_expr) = NULL; }
#line 2928 "parser.c"
    break;

  case 222: /* return_statement: RETURN_SY expression ';'  */
#line 1042 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewReturnStmt(Cg->tokenLoc, CurrentScope, (yyvsp[-1].sc_expr)); }
#line 2934 "parser.c"
    break;

  case 223: /* return_statement: RETURN_SY ';'  */
#line 1044 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewReturnStmt(Cg->tokenLoc, CurrentScope, NULL); }
#line 2940 "parser.c"
    break;

  case 231: /* constant: INTCONST_SY  */
#line 1071 "parser.y"
                              { (yyval.sc_expr) = (expr *) NewIConstNode(ICONST_OP, (yyvsp[0].sc_int), TYPE_BASE_CINT); }
#line 2946 "parser.c"
    break;

  case 232: /* constant: CFLOATCONST_SY  */
#line 1073 "parser.y"
                              { int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, ' ');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 2954 "parser.c"
    break;

  case 233: /* constant: FLOATCONST_SY  */
#line 1077 "parser.y"
                              { int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, 'f');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 2962 "parser.c"
    break;

  case 234: /* constant: FLOATHCONST_SY  */
#line 1081 "parser.y"
                              { int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, 'h');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 2970 "parser.c"
    break;

  case 235: /* constant: FLOATXCONST_SY  */
#line 1085 "parser.y"
                              {int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, 'x');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 2978 "parser.c"
    break;


#line 2982 "parser.c"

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

#line 1101 "parser.y"


