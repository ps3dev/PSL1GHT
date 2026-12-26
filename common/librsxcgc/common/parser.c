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
#define YYFINAL  51
/* YYLAST -- Last index in YYTABLE.  */
#define YYLAST   1811

/* YYNTOKENS -- Number of terminals.  */
#define YYNTOKENS  90
/* YYNNTS -- Number of nonterminals.  */
#define YYNNTS  96
/* YYNRULES -- Number of rules.  */
#define YYNRULES  238
/* YYNSTATES -- Number of states.  */
#define YYNSTATES  390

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
       0,   254,   254,   255,   262,   264,   265,   269,   271,   273,
     277,   284,   286,   291,   293,   295,   297,   299,   301,   303,
     308,   310,   312,   314,   316,   318,   320,   324,   326,   330,
     332,   340,   342,   344,   346,   348,   350,   352,   354,   366,
     368,   370,   378,   386,   388,   396,   398,   406,   408,   410,
     419,   421,   423,   427,   437,   439,   441,   443,   447,   448,
     451,   455,   456,   459,   461,   480,   480,   485,   486,   487,
     491,   492,   499,   501,   505,   507,   509,   513,   515,   517,
     519,   521,   523,   525,   529,   533,   538,   539,   541,   558,
     560,   564,   566,   571,   572,   575,   581,   594,   596,   598,
     600,   602,   606,   608,   620,   622,   626,   634,   635,   636,
     638,   640,   648,   649,   651,   653,   655,   657,   662,   663,
     666,   668,   673,   675,   679,   681,   689,   690,   692,   694,
     696,   698,   700,   708,   712,   720,   721,   723,   725,   733,
     734,   736,   744,   745,   747,   755,   756,   758,   760,   762,
     770,   771,   773,   781,   782,   790,   791,   799,   800,   808,
     809,   817,   818,   826,   827,   831,   839,   840,   842,   844,
     846,   848,   850,   858,   860,   864,   872,   873,   876,   877,
     878,   879,   880,   881,   882,   883,   887,   888,   889,   894,
     895,   902,   904,   912,   914,   922,   926,   928,   932,   940,
     942,   946,   950,   958,   959,   963,   964,   972,   974,   978,
     986,   988,   990,   994,   996,  1001,  1005,  1006,  1011,  1015,
    1017,  1020,  1021,  1035,  1037,  1044,  1046,  1054,  1055,  1058,
    1061,  1064,  1067,  1070,  1073,  1075,  1079,  1083,  1087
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

#define YYPACT_NINF (-259)

#define yypact_value_is_default(Yyn) \
  ((Yyn) == YYPACT_NINF)

#define YYTABLE_NINF (-232)

#define yytable_value_is_error(Yyn) \
  0

/* YYPACT[STATE-NUM] -- Index in YYTABLE of the portion describing
   STATE-NUM.  */
static const yytype_int16 yypact[] =
{
    1610,  -259,  -259,  -259,   -48,  -259,  -259,  -259,  -259,  -259,
    -259,  -259,  -259,  1748,  -259,  -259,  -259,     5,  -259,     5,
    1748,  -259,  -259,  -259,  -259,  1558,  -259,  -259,     6,  -259,
     779,  -259,  1748,  1748,  1748,  1748,  1748,  -259,   -55,   -55,
    -259,   383,  -259,  -259,  -259,  -259,    18,  -259,  -259,  -259,
    -259,  -259,  -259,    59,  -259,    42,  -259,    25,    57,    86,
    1386,   117,  -259,  -259,  -259,  -259,  -259,  -259,  -259,  -259,
    -259,  -259,  -259,  -259,  -259,  1662,  -259,  1662,    89,  -259,
      92,   846,   724,  -259,  -259,  -259,   104,   106,  -259,  1284,
    1284,   897,   113,  -259,  -259,   651,   161,  1284,  1284,  1284,
    1284,  -259,     6,   137,  -259,  -259,  -259,    44,  -259,  -259,
      88,   110,    29,    28,    20,   131,   133,   130,   219,   -27,
    -259,   135,  -259,  -259,  -259,  -259,   724,  -259,  -259,  -259,
    -259,   724,  -259,   456,   529,  -259,  -259,  -259,  -259,  -259,
     590,    78,  -259,   211,  -259,   212,  -259,     5,  -259,     7,
     948,  -259,  -259,  -259,    37,  -259,  1009,  -259,     7,    22,
      46,  -259,   153,   163,   201,  -259,  1472,  -259,  -259,  1515,
    -259,  -259,  -259,   137,   169,   172,  -259,  1335,  1335,    32,
    -259,  -259,  -259,   173,  1335,   164,  -259,    47,    62,   -15,
    -259,  -259,  -259,  -259,   174,  1335,  1335,  1335,  1335,  1335,
    1335,  -259,  -259,  1335,  1070,  1335,    23,  1335,  1335,  1335,
    1335,  1335,  1335,  1335,  1335,  1335,  1335,  1335,  1335,  1335,
    1335,  1335,  1335,  1335,  1335,  1335,  -259,  -259,  -259,   222,
    -259,  -259,   456,  -259,  -259,     7,   178,  -259,   180,  -259,
    1335,   201,  -259,  -259,  -259,  -259,   948,    14,  -259,  -259,
    -259,   167,  -259,  -259,   176,  -259,   182,   179,  1705,  -259,
    -259,  1748,  -259,  -259,  -259,  -259,  -259,   183,  -259,   177,
    -259,   181,  1335,  1335,  -259,  1335,  -259,   210,  -259,    65,
    -259,  -259,  -259,  -259,  -259,  -259,  -259,   185,   186,  -259,
     184,  -259,  -259,  -259,  -259,  -259,  -259,    88,    88,   110,
     110,    29,    29,    29,    29,    28,    28,    20,   131,   133,
     130,   219,   187,   724,  -259,   195,  1121,  -259,  -259,  -259,
    -259,   109,     4,  1429,   201,  -259,   948,  1172,  -259,  -259,
    1335,  -259,   724,  -259,  -259,  -259,   189,  1335,  -259,  -259,
    1335,  -259,  1335,  -259,  -259,  -259,   200,   785,  -259,   191,
     196,  -259,  -259,   201,   194,  -259,  -259,   197,   203,  -259,
    -259,   198,  -259,  -259,  -259,  1233,  -259,  -259,   202,   948,
     213,  -259,  -259,   204,  -259,   205,   948,    74,   218,   214,
    -259,   724,    80,   948,  -259,  -259,  -259,  -259,  -259,  -259
};

/* YYDEFACT[STATE-NUM] -- Default reduction number in state STATE-NUM.
   Performed when YYTABLE does not specify something else to do.  Zero
   means the default is an error.  */
static const yytype_uint8 yydefact[] =
{
       0,    38,    34,    39,     0,    44,    32,    47,    45,    49,
      31,    46,    48,     0,    40,    41,    43,    60,    35,     0,
       0,   231,    42,    33,     6,     0,     2,     4,     0,    11,
      13,    20,     0,     0,     0,     0,     0,    36,    52,     0,
       5,     0,    37,     9,    19,   233,    54,    59,    58,    57,
      12,     1,     3,    78,     7,     0,    27,    29,    72,    74,
       0,     0,    77,    26,    21,    23,    22,    25,    24,    14,
      16,    15,    18,    17,   201,     0,    53,     0,     0,   235,
       0,     0,     0,   236,   237,   238,     0,     0,   234,     0,
       0,     0,     0,   208,   174,     0,     0,     0,     0,     0,
       0,   205,     0,    20,   107,   104,   112,   126,   133,   135,
     139,   142,   145,   150,   153,   155,   157,   159,   161,   163,
     166,     0,   209,   206,   176,   177,     0,   179,   180,   183,
     186,     0,   178,     0,     0,   203,   181,   221,   182,   187,
       0,     0,   184,     0,   106,   232,   108,     0,     8,     0,
       0,   175,    65,    73,     0,    85,     0,    95,     0,    86,
       0,    89,     0,    94,     0,    63,     0,    61,    64,     0,
     193,   194,   191,     0,     0,     0,   215,     0,     0,   126,
     128,   127,   226,     0,     0,     0,    86,     0,     0,     0,
     129,   130,   131,   132,    29,     0,     0,     0,     0,     0,
       0,   114,   113,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,   185,   188,   196,   176,
     202,   200,     0,   173,   204,     0,     0,   216,   219,   207,
       0,     0,    55,    56,   230,    28,     0,     0,    30,    97,
      67,     0,    75,    81,     0,    84,    91,    10,     0,    82,
      83,     0,    79,    50,    62,    51,   192,     0,   218,     0,
     225,     0,     0,     0,   110,     0,   109,     0,   189,     0,
     124,   168,   169,   170,   171,   172,   167,     0,   119,   120,
       0,   228,   115,   227,   136,   137,   138,   140,   141,   144,
     143,   149,   148,   146,   147,   151,   152,   154,   156,   158,
     160,   162,     0,     0,   199,   217,     0,   222,   105,   232,
     102,     0,     0,     0,     0,    80,     0,     0,    90,    96,
       0,   198,     0,   134,   123,   122,     0,     0,   111,   117,
       0,   116,     0,   195,   197,   223,     0,     0,    98,     0,
       0,    66,    68,     0,     0,    92,    88,     0,     0,   210,
     213,     0,   125,   121,   164,     0,    99,   103,     0,     0,
      70,    76,    87,     0,   190,     0,     0,     0,     0,     0,
     211,     0,     0,     0,   100,    71,    69,   212,   214,   101
};

/* YYPGOTO[NTERM-NUM].  */
static const yytype_int16 yypgoto[] =
{
    -259,  -259,   257,     1,   -93,   -37,    11,  -259,    48,   136,
       0,   254,   258,   259,   260,   261,  -259,   248,  -259,   291,
    -259,   236,   -39,  -259,  -259,  -259,  -259,   -20,  -259,  -259,
     -13,  -259,  -259,  -259,    58,  -259,  -259,  -138,  -258,  -259,
      76,  -259,    85,  -259,  -259,  -259,  -259,    26,  -180,   -19,
      -8,   -52,    -7,    95,    97,    98,    99,   101,  -259,  -108,
    -259,     3,    56,  -259,   -67,  -117,  -116,  -259,  -259,  -259,
    -259,  -259,  -259,  -259,   175,    96,   188,  -131,  -259,    87,
    -259,  -259,  -259,  -259,  -173,   -35,  -134,  -259,  -259,  -259,
    -259,   190,     2,  -259,   -12,  -259
};

/* YYDEFGOTO[NTERM-NUM].  */
static const yytype_int16 yydefgoto[] =
{
       0,    25,    26,   101,   157,    28,    29,    30,    55,    56,
     173,    32,    33,    34,    35,    36,    37,    75,    38,    46,
      39,   166,   167,   153,   250,   323,   379,   194,    58,    59,
     254,    60,   257,   160,   161,   162,   163,   320,   321,   104,
     105,   106,   107,   287,   288,   187,   279,   108,   109,   110,
     111,   112,   113,   114,   115,   116,   117,   118,   119,   120,
     121,   122,   168,    41,   123,   124,   125,   126,   127,   128,
     129,   130,   131,   132,   133,   231,   134,   135,   136,   137,
     138,   139,   140,   236,   269,   237,   141,   346,   142,   292,
     143,   242,    42,   144,   145,   146
};

/* YYTABLE[YYPACT[STATE-NUM]] -- What to do in state STATE-NUM.  If
   positive, shift that token.  If negative, reduce the rule whose
   number is the opposite.  If YYTABLE_NINF, syntax error.  */
static const yytype_int16 yytable[] =
{
      31,    27,   185,   234,   102,    48,   238,    48,    57,   226,
     227,   271,   248,    31,   229,   175,    62,   224,    43,    47,
      31,    47,    74,   158,    44,    31,    27,   294,   295,   296,
      61,    50,    31,    31,    31,    31,    31,    45,    45,    45,
     218,   103,   349,    69,    70,    71,    72,    73,   255,   196,
     197,   198,   199,   200,   -11,    45,    40,   214,   277,   212,
      31,   278,  -165,   219,   228,    21,    53,    53,   215,    45,
     213,   159,    54,  -231,   201,    31,   165,    31,   165,   202,
     350,    40,   -11,   291,   174,   251,   201,   195,   147,   322,
      62,   202,   333,   150,   183,   103,   102,   102,   188,   216,
     217,   234,   151,   235,    61,   204,   186,   205,   148,   149,
     206,   377,   203,   258,   273,   180,   181,   204,   382,   205,
     259,   274,   206,   190,   191,   192,   193,   264,   152,   275,
     264,   164,   337,   103,   103,   244,   276,    62,   256,   338,
     103,   383,   244,   345,   239,   240,    62,   383,   384,   243,
     247,    61,   262,   249,   389,   170,   154,   358,   171,   155,
      61,   156,   301,   302,   303,   304,    31,   165,   329,    31,
     165,   207,   208,   209,   179,   179,   347,   176,   348,   177,
     268,   188,   179,   179,   179,   179,   184,   268,   355,   210,
     211,   297,   298,   189,   293,   102,   343,   344,   280,   281,
     282,   283,   284,   285,   299,   300,   286,   289,   290,   367,
     195,   305,   306,    76,    76,   359,   360,   220,   222,   255,
     221,   158,   223,    62,   225,   241,  -229,   260,   312,   319,
     261,   238,   103,    45,   364,   266,   267,    61,   272,   270,
     324,   179,   150,   313,   316,   367,   247,   240,   336,   249,
     326,   331,   325,   340,   327,   332,   330,   342,    31,   339,
     341,    31,   149,   361,   387,   388,   365,   368,   371,   369,
     380,   385,   186,   372,   374,   376,   334,   373,   335,   381,
     386,   378,    52,   315,    64,   245,   102,    77,    65,    66,
      67,    68,   179,   179,   179,   179,   179,   179,   179,   179,
     179,   179,   179,   179,   179,   179,   179,   179,   179,   179,
      49,   353,   354,   169,   357,   307,   328,   318,   308,   268,
     309,   232,   310,    31,   352,   311,   247,   317,   314,   249,
     375,     0,     0,   268,     0,     0,     0,     0,     0,     0,
     362,   370,     0,   363,   252,     0,     0,   247,     0,     0,
     249,     0,     0,     0,     0,     0,     0,   179,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,   247,
       0,     0,   249,     0,     0,     0,   247,     0,     0,   249,
       0,     0,     0,   247,     1,     0,   249,     0,     0,     0,
       0,     0,     0,     2,    78,     0,    79,     0,     3,    80,
       0,    81,    82,     0,     0,     4,     5,     6,    83,    84,
      85,    86,   179,     0,     0,    45,    87,     7,     8,     9,
      10,    88,    11,     0,     0,    89,     0,   179,    12,    13,
      90,     0,    91,    14,    15,    16,     0,    17,     0,    18,
      19,     0,    20,    21,    22,     0,    23,    92,     0,    93,
       0,     0,    94,     0,     0,     0,    95,     1,    96,     0,
      74,     0,    97,    98,    99,   100,     2,    78,     0,    79,
       0,     3,    80,     0,    81,    82,     0,     0,     4,     5,
       6,    83,    84,    85,    86,     0,     0,     0,    45,    87,
       7,     8,     9,    10,    88,    11,     0,     0,    89,     0,
       0,    12,    13,    90,     0,    91,    14,    15,    16,     0,
      17,     0,    18,    19,     0,    20,    21,    22,     0,    23,
      92,     0,    93,     0,     0,   230,     0,     0,     0,    95,
       1,    96,     0,    74,     0,    97,    98,    99,   100,     2,
      78,     0,    79,     0,     3,    80,     0,    81,    82,     0,
       0,     4,     5,     6,    83,    84,    85,    86,     0,     0,
       0,    45,    87,     7,     8,     9,    10,    88,    11,     0,
       0,    89,     0,     0,    12,    13,    90,     0,    91,    14,
      15,    16,     0,    17,     0,    18,    19,     0,    20,    21,
      22,     1,    23,    92,     0,    93,     0,     0,   233,     0,
       2,     0,    95,    79,    96,     3,    74,     0,    97,    98,
      99,   100,     0,     5,     6,    83,    84,    85,     0,     0,
       0,     0,    45,     0,     7,     8,     9,    10,    88,    11,
       0,     0,    89,     0,     0,    12,    13,    90,     0,     0,
      14,    15,    16,     0,    17,     0,    18,    19,     0,    20,
      21,    22,     1,    23,     0,     0,  -220,     0,     0,     0,
       0,     2,     0,    95,    79,     0,     3,     0,     0,    97,
      98,    99,   100,     0,     5,     6,    83,    84,    85,     0,
       0,     0,     0,    45,     0,     7,     8,     9,    10,    88,
      11,     0,     0,    89,     0,     0,    12,    13,    90,     0,
       0,    14,    15,    16,     0,    17,     0,    18,    19,     0,
       0,    21,    22,     0,    23,     0,     0,     0,     0,     0,
       0,     0,     0,     0,    95,     1,     0,     0,     0,     0,
      97,    98,    99,   100,     2,    78,     0,    79,     0,     0,
      80,     0,    81,    82,     0,     0,     0,     0,     6,    83,
      84,    85,    86,     0,     0,     0,    45,    87,     0,     0,
       0,    10,    88,     0,     0,     0,    89,     0,     0,     0,
       0,    90,     0,    91,     0,     0,     0,     0,    17,     0,
      18,    19,     0,     0,    21,     0,     1,    23,    92,     0,
      93,     0,     0,     0,     3,     2,     0,    95,    79,    96,
       0,    74,     5,    97,    98,    99,   100,     0,     0,     6,
      83,    84,    85,     7,     8,     9,     0,    45,    11,     0,
       0,     0,    10,    88,    12,    63,     0,    89,     0,    14,
      15,    16,    90,     0,     0,     0,     0,     0,     0,    17,
      22,    18,    19,     0,     0,    21,     0,     1,    23,     0,
       0,     0,     0,     0,   366,     0,     2,     0,    95,    79,
       0,     0,   246,     0,    97,    98,    99,   100,     0,     0,
       6,    83,    84,    85,     0,     0,     0,     0,    45,     0,
       0,     0,     0,    10,    88,     0,     0,     0,    89,     0,
       0,     0,     0,    90,     0,     0,     0,     0,     1,     0,
      17,     0,    18,    19,     0,     0,    21,     2,     0,    23,
      79,     0,   172,     0,     0,     0,     0,     0,     0,    95,
       0,     6,    83,    84,    85,    97,    98,    99,   100,    45,
       0,     0,     0,     0,    10,    88,     0,     0,     0,    89,
       0,     0,     0,     0,    90,     0,     0,     0,     0,     1,
       0,    17,     0,    18,    19,     0,     0,    21,     2,     0,
      23,    79,     0,   182,     0,     0,     0,     0,     0,     0,
      95,     0,     6,    83,    84,    85,    97,    98,    99,   100,
      45,     0,     0,     0,     0,    10,    88,     0,     0,     0,
      89,     0,     0,     0,     0,    90,     0,     0,     0,     0,
       0,     0,    17,     0,    18,    19,     0,     0,    21,     0,
       1,    23,     0,     0,     0,     0,     0,     0,     0,     2,
       0,    95,    79,     0,     0,   246,     0,    97,    98,    99,
     100,     0,     0,     6,    83,    84,    85,     0,     0,     0,
       0,    45,     0,     0,     0,     0,    10,    88,     0,     0,
       0,    89,     0,     0,     0,     0,    90,     0,     0,     0,
       0,     0,     0,    17,     0,    18,    19,     0,     0,    21,
       0,     1,    23,     0,     0,     0,     0,     0,     0,     0,
       2,     0,    95,    79,     0,   253,     0,     0,    97,    98,
      99,   100,     0,     0,     6,    83,    84,    85,     0,     0,
       0,     0,    45,     0,     0,     0,     0,    10,    88,     0,
       0,     0,    89,     0,     0,     0,     0,    90,     0,     0,
       0,     0,     1,     0,    17,     0,    18,    19,     0,     0,
      21,     2,     0,    23,    79,     0,     0,     0,     0,     0,
       0,     0,     0,    95,  -118,     6,    83,    84,    85,    97,
      98,    99,   100,    45,     0,     0,     0,     0,    10,    88,
       0,     0,     0,    89,     0,     0,     0,     0,    90,     0,
       0,     0,     0,     1,     0,    17,     0,    18,    19,     0,
       0,    21,     2,     0,    23,    79,     0,  -224,     0,     0,
       0,     0,     0,     0,    95,     0,     6,    83,    84,    85,
      97,    98,    99,   100,    45,     0,     0,     0,     0,    10,
      88,     0,     0,     0,    89,     0,     0,     0,     0,    90,
       0,     0,     0,     0,     0,     0,    17,     0,    18,    19,
       0,     0,    21,     0,     1,    23,     0,     0,     0,     0,
       0,     0,     0,     2,     0,    95,    79,     0,   356,     0,
       0,    97,    98,    99,   100,     0,     0,     6,    83,    84,
      85,     0,     0,     0,     0,    45,     0,     0,     0,     0,
      10,    88,     0,     0,     0,    89,     0,     0,     0,     0,
      90,     0,     0,     0,     0,     1,     0,    17,     0,    18,
      19,     0,     0,    21,     2,     0,    23,    79,     0,     0,
       0,     0,     0,     0,     0,     0,    95,  -220,     6,    83,
      84,    85,    97,    98,    99,   100,    45,     0,     0,     0,
       0,    10,    88,     0,     0,     0,    89,     0,     0,     0,
       0,    90,     0,     0,     0,     0,     1,     0,    17,     0,
      18,    19,     0,     0,    21,     2,     0,    23,    79,     0,
       0,     0,     0,     0,     0,     0,     0,   178,     0,     6,
      83,    84,    85,    97,    98,    99,   100,    45,     0,     0,
       0,     0,    10,    88,     0,     0,     0,    89,     0,     0,
       0,     0,    90,     0,     0,     0,     0,     1,     0,    17,
       0,    18,    19,     0,     0,    21,     2,     0,    23,     0,
       0,     3,     0,     0,     0,     0,     0,     0,    95,     5,
       6,     0,     0,     0,    97,    98,    99,   100,     0,     0,
       7,     8,     9,    10,     0,    11,     0,     0,     0,     0,
       1,    12,    13,     0,     0,     0,    14,    15,    16,     2,
      17,     0,    18,    19,     3,    20,    21,    22,     0,    23,
       0,     4,     5,     6,     0,     0,     0,     0,     0,     0,
     -93,    45,     0,     7,     8,     9,    10,     0,    11,     0,
       0,     0,     0,     1,    12,    13,     0,     0,     0,    14,
      15,    16,     2,    17,     0,    18,    19,     3,    20,    21,
      22,     0,    23,     0,     4,     5,     6,     0,     0,     0,
       0,   351,     0,     0,     0,     0,     7,     8,     9,    10,
       0,    11,     0,     0,     0,     0,     1,    12,    13,     0,
       0,     0,    14,    15,    16,     2,    17,     0,    18,    19,
       3,    20,    21,    22,     0,    23,     0,     4,     5,     6,
       0,   263,     0,     0,     0,     0,     0,     0,     0,     7,
       8,     9,    10,     0,    11,     0,     0,     0,    51,     1,
      12,    13,     0,     0,     0,    14,    15,    16,     2,    17,
       0,    18,    19,     3,    20,    21,    22,     0,    23,     0,
       4,     5,     6,     0,   265,     0,     0,     0,     0,     0,
       0,     0,     7,     8,     9,    10,     0,    11,     0,     0,
       0,     0,     0,    12,    13,     0,     0,     0,    14,    15,
      16,     1,    17,     0,    18,    19,     0,    20,    21,    22,
       2,    23,     0,     0,    24,     3,     0,     0,     0,     0,
       0,     0,     4,     5,     6,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     7,     8,     9,    10,     0,    11,
       0,     0,     0,     0,     0,    12,    13,     0,     0,     0,
      14,    15,    16,     1,    17,     0,    18,    19,     0,    20,
      21,    22,     2,    23,     0,     0,    24,     3,     0,     0,
       0,     0,     0,     0,     4,     5,     6,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     7,     8,     9,    10,
       0,    11,     0,     0,     0,     0,     1,    12,    13,     0,
       0,     0,    14,    15,    16,     2,    17,     0,    18,    19,
       3,    20,    21,    22,     0,    23,     0,     0,     5,     6,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     7,
       8,     9,    10,     0,    11,     0,     0,     0,     0,     1,
      12,    13,     0,     0,     0,    14,    15,    16,     2,    17,
       0,    18,    19,     3,    20,    21,    22,     0,    23,     0,
       0,     5,     6,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     7,     8,     9,    10,     0,    11,     0,     0,
       0,     0,     0,    12,    13,     0,     0,     0,    14,    15,
      16,     0,    17,     0,    18,    19,     0,     0,    21,    22,
       0,    23
};

static const yytype_int16 yycheck[] =
{
       0,     0,    95,   134,    41,    17,   140,    19,    28,   126,
     126,   184,   150,    13,   131,    82,    28,    44,    66,    17,
      20,    19,    77,    60,    13,    25,    25,   207,   208,   209,
      28,    20,    32,    33,    34,    35,    36,    32,    32,    32,
      20,    41,    38,    32,    33,    34,    35,    36,   156,     5,
       6,     7,     8,     9,    32,    32,     0,    29,    73,    30,
      60,    76,    89,    43,   131,    60,    60,    60,    40,    32,
      41,    60,    66,    14,    42,    75,    75,    77,    77,    47,
      76,    25,    60,    60,    81,    48,    42,    73,    70,    75,
     102,    47,   272,    68,    91,    95,   133,   134,    95,    71,
      72,   232,    77,   140,   102,    73,    95,    75,    66,    67,
      78,   369,    68,    67,    67,    89,    90,    73,   376,    75,
      74,    74,    78,    97,    98,    99,   100,   166,    71,    67,
     169,    14,    67,   133,   134,   147,    74,   149,   158,    74,
     140,    67,   154,   316,    66,    67,   158,    67,    74,   147,
     150,   149,   164,   150,    74,    66,    70,   330,    66,    73,
     158,    75,   214,   215,   216,   217,   166,   166,   261,   169,
     169,    83,    84,    85,    89,    90,    67,    73,    69,    73,
     177,   178,    97,    98,    99,   100,    73,   184,   326,    79,
      80,   210,   211,    32,   206,   232,   313,   313,   195,   196,
     197,   198,   199,   200,   212,   213,   203,   204,   205,   347,
      73,   218,   219,    38,    39,   332,   332,    86,    88,   327,
      87,   258,     3,   235,    89,    14,    14,    74,   225,   241,
      67,   365,   232,    32,   342,    66,    64,   235,    74,    66,
      73,   156,    68,    21,    66,   383,   246,    67,    38,   246,
      68,    74,    76,    67,    75,    74,    73,    70,   258,    74,
      76,   261,    67,    74,   381,   381,    66,    76,    74,    73,
      66,    53,   261,    76,    76,    73,   273,    74,   275,    74,
      66,    68,    25,   235,    30,   149,   323,    39,    30,    30,
      30,    30,   207,   208,   209,   210,   211,   212,   213,   214,
     215,   216,   217,   218,   219,   220,   221,   222,   223,   224,
      19,   323,   324,    77,   327,   220,   258,   241,   221,   316,
     222,   133,   223,   323,   323,   224,   326,   240,   232,   326,
     365,    -1,    -1,   330,    -1,    -1,    -1,    -1,    -1,    -1,
     337,   353,    -1,   340,   154,    -1,    -1,   347,    -1,    -1,
     347,    -1,    -1,    -1,    -1,    -1,    -1,   272,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,   369,
      -1,    -1,   369,    -1,    -1,    -1,   376,    -1,    -1,   376,
      -1,    -1,    -1,   383,     1,    -1,   383,    -1,    -1,    -1,
      -1,    -1,    -1,    10,    11,    -1,    13,    -1,    15,    16,
      -1,    18,    19,    -1,    -1,    22,    23,    24,    25,    26,
      27,    28,   327,    -1,    -1,    32,    33,    34,    35,    36,
      37,    38,    39,    -1,    -1,    42,    -1,   342,    45,    46,
      47,    -1,    49,    50,    51,    52,    -1,    54,    -1,    56,
      57,    -1,    59,    60,    61,    -1,    63,    64,    -1,    66,
      -1,    -1,    69,    -1,    -1,    -1,    73,     1,    75,    -1,
      77,    -1,    79,    80,    81,    82,    10,    11,    -1,    13,
      -1,    15,    16,    -1,    18,    19,    -1,    -1,    22,    23,
      24,    25,    26,    27,    28,    -1,    -1,    -1,    32,    33,
      34,    35,    36,    37,    38,    39,    -1,    -1,    42,    -1,
      -1,    45,    46,    47,    -1,    49,    50,    51,    52,    -1,
      54,    -1,    56,    57,    -1,    59,    60,    61,    -1,    63,
      64,    -1,    66,    -1,    -1,    69,    -1,    -1,    -1,    73,
       1,    75,    -1,    77,    -1,    79,    80,    81,    82,    10,
      11,    -1,    13,    -1,    15,    16,    -1,    18,    19,    -1,
      -1,    22,    23,    24,    25,    26,    27,    28,    -1,    -1,
      -1,    32,    33,    34,    35,    36,    37,    38,    39,    -1,
      -1,    42,    -1,    -1,    45,    46,    47,    -1,    49,    50,
      51,    52,    -1,    54,    -1,    56,    57,    -1,    59,    60,
      61,     1,    63,    64,    -1,    66,    -1,    -1,    69,    -1,
      10,    -1,    73,    13,    75,    15,    77,    -1,    79,    80,
      81,    82,    -1,    23,    24,    25,    26,    27,    -1,    -1,
      -1,    -1,    32,    -1,    34,    35,    36,    37,    38,    39,
      -1,    -1,    42,    -1,    -1,    45,    46,    47,    -1,    -1,
      50,    51,    52,    -1,    54,    -1,    56,    57,    -1,    59,
      60,    61,     1,    63,    -1,    -1,    66,    -1,    -1,    -1,
      -1,    10,    -1,    73,    13,    -1,    15,    -1,    -1,    79,
      80,    81,    82,    -1,    23,    24,    25,    26,    27,    -1,
      -1,    -1,    -1,    32,    -1,    34,    35,    36,    37,    38,
      39,    -1,    -1,    42,    -1,    -1,    45,    46,    47,    -1,
      -1,    50,    51,    52,    -1,    54,    -1,    56,    57,    -1,
      -1,    60,    61,    -1,    63,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    73,     1,    -1,    -1,    -1,    -1,
      79,    80,    81,    82,    10,    11,    -1,    13,    -1,    -1,
      16,    -1,    18,    19,    -1,    -1,    -1,    -1,    24,    25,
      26,    27,    28,    -1,    -1,    -1,    32,    33,    -1,    -1,
      -1,    37,    38,    -1,    -1,    -1,    42,    -1,    -1,    -1,
      -1,    47,    -1,    49,    -1,    -1,    -1,    -1,    54,    -1,
      56,    57,    -1,    -1,    60,    -1,     1,    63,    64,    -1,
      66,    -1,    -1,    -1,    15,    10,    -1,    73,    13,    75,
      -1,    77,    23,    79,    80,    81,    82,    -1,    -1,    24,
      25,    26,    27,    34,    35,    36,    -1,    32,    39,    -1,
      -1,    -1,    37,    38,    45,    46,    -1,    42,    -1,    50,
      51,    52,    47,    -1,    -1,    -1,    -1,    -1,    -1,    54,
      61,    56,    57,    -1,    -1,    60,    -1,     1,    63,    -1,
      -1,    -1,    -1,    -1,    69,    -1,    10,    -1,    73,    13,
      -1,    -1,    77,    -1,    79,    80,    81,    82,    -1,    -1,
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
      -1,    15,    -1,    -1,    -1,    -1,    -1,    -1,    73,    23,
      24,    -1,    -1,    -1,    79,    80,    81,    82,    -1,    -1,
      34,    35,    36,    37,    -1,    39,    -1,    -1,    -1,    -1,
       1,    45,    46,    -1,    -1,    -1,    50,    51,    52,    10,
      54,    -1,    56,    57,    15,    59,    60,    61,    -1,    63,
      -1,    22,    23,    24,    -1,    -1,    -1,    -1,    -1,    -1,
      74,    32,    -1,    34,    35,    36,    37,    -1,    39,    -1,
      -1,    -1,    -1,     1,    45,    46,    -1,    -1,    -1,    50,
      51,    52,    10,    54,    -1,    56,    57,    15,    59,    60,
      61,    -1,    63,    -1,    22,    23,    24,    -1,    -1,    -1,
      -1,    72,    -1,    -1,    -1,    -1,    34,    35,    36,    37,
      -1,    39,    -1,    -1,    -1,    -1,     1,    45,    46,    -1,
      -1,    -1,    50,    51,    52,    10,    54,    -1,    56,    57,
      15,    59,    60,    61,    -1,    63,    -1,    22,    23,    24,
      -1,    69,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    34,
      35,    36,    37,    -1,    39,    -1,    -1,    -1,     0,     1,
      45,    46,    -1,    -1,    -1,    50,    51,    52,    10,    54,
      -1,    56,    57,    15,    59,    60,    61,    -1,    63,    -1,
      22,    23,    24,    -1,    69,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    34,    35,    36,    37,    -1,    39,    -1,    -1,
      -1,    -1,    -1,    45,    46,    -1,    -1,    -1,    50,    51,
      52,     1,    54,    -1,    56,    57,    -1,    59,    60,    61,
      10,    63,    -1,    -1,    66,    15,    -1,    -1,    -1,    -1,
      -1,    -1,    22,    23,    24,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    34,    35,    36,    37,    -1,    39,
      -1,    -1,    -1,    -1,    -1,    45,    46,    -1,    -1,    -1,
      50,    51,    52,     1,    54,    -1,    56,    57,    -1,    59,
      60,    61,    10,    63,    -1,    -1,    66,    15,    -1,    -1,
      -1,    -1,    -1,    -1,    22,    23,    24,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    34,    35,    36,    37,
      -1,    39,    -1,    -1,    -1,    -1,     1,    45,    46,    -1,
      -1,    -1,    50,    51,    52,    10,    54,    -1,    56,    57,
      15,    59,    60,    61,    -1,    63,    -1,    -1,    23,    24,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    34,
      35,    36,    37,    -1,    39,    -1,    -1,    -1,    -1,     1,
      45,    46,    -1,    -1,    -1,    50,    51,    52,    10,    54,
      -1,    56,    57,    15,    59,    60,    61,    -1,    63,    -1,
      -1,    23,    24,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    34,    35,    36,    37,    -1,    39,    -1,    -1,
      -1,    -1,    -1,    45,    46,    -1,    -1,    -1,    50,    51,
      52,    -1,    54,    -1,    56,    57,    -1,    -1,    60,    61,
      -1,    63
};

/* YYSTOS[STATE-NUM] -- The symbol kind of the accessing symbol of
   state STATE-NUM.  */
static const yytype_uint8 yystos[] =
{
       0,     1,    10,    15,    22,    23,    24,    34,    35,    36,
      37,    39,    45,    46,    50,    51,    52,    54,    56,    57,
      59,    60,    61,    63,    66,    91,    92,    93,    95,    96,
      97,   100,   101,   102,   103,   104,   105,   106,   108,   110,
     152,   153,   182,    66,    96,    32,   109,   182,   184,   109,
      96,     0,    92,    60,    66,    98,    99,   117,   118,   119,
     121,   182,   184,    46,   101,   102,   103,   104,   105,    96,
      96,    96,    96,    96,    77,   107,   164,   107,    11,    13,
      16,    18,    19,    25,    26,    27,    28,    33,    38,    42,
      47,    49,    64,    66,    69,    73,    75,    79,    80,    81,
      82,    93,    95,   100,   129,   130,   131,   132,   137,   138,
     139,   140,   141,   142,   143,   144,   145,   146,   147,   148,
     149,   150,   151,   154,   155,   156,   157,   158,   159,   160,
     161,   162,   163,   164,   166,   167,   168,   169,   170,   171,
     172,   176,   178,   180,   183,   184,   185,    70,    66,    67,
      68,    77,    71,   113,    70,    73,    75,    94,    95,    96,
     123,   124,   125,   126,    14,    93,   111,   112,   152,   111,
      66,    66,    66,   100,   151,   154,    73,    73,    73,   132,
     137,   137,    66,   151,    73,    94,    96,   135,   151,    32,
     137,   137,   137,   137,   117,    73,     5,     6,     7,     8,
       9,    42,    47,    68,    73,    75,    78,    83,    84,    85,
      79,    80,    30,    41,    29,    40,    71,    72,    20,    43,
      86,    87,    88,     3,    44,    89,   155,   156,   154,   155,
      69,   165,   166,    69,   167,    95,   173,   175,   176,    66,
      67,    14,   181,   182,   184,    99,    77,   100,   127,   151,
     114,    48,   181,    76,   120,   149,   117,   122,    67,    74,
      74,    67,   184,    69,   112,    69,    66,    64,   151,   174,
      66,   174,    74,    67,    74,    67,    74,    73,    76,   136,
     151,   151,   151,   151,   151,   151,   151,   133,   134,   151,
     151,    60,   179,   184,   138,   138,   138,   139,   139,   140,
     140,   141,   141,   141,   141,   142,   142,   143,   144,   145,
     146,   147,   151,    21,   165,    98,    66,   169,   130,   184,
     127,   128,    75,   115,    73,    76,    68,    75,   124,    94,
      73,    74,    74,   138,   151,   151,    38,    67,    74,    74,
      67,    76,    70,   155,   156,   174,   177,    67,    69,    38,
      76,    72,    93,   184,   184,   127,    76,   120,   174,   155,
     156,    74,   151,   151,   149,    66,    69,   127,    76,    73,
     184,    74,    76,    74,    76,   175,    73,   128,    68,   116,
      66,    74,   128,    67,    74,    53,    66,   155,   156,    74
};

/* YYR1[RULE-NUM] -- Symbol kind of the left-hand side of rule RULE-NUM.  */
static const yytype_uint8 yyr1[] =
{
       0,    90,    91,    91,    92,    92,    92,    93,    93,    93,
      94,    95,    95,    96,    96,    96,    96,    96,    96,    96,
      97,    97,    97,    97,    97,    97,    97,    98,    98,    99,
      99,   100,   100,   100,   100,   100,   100,   100,   100,   101,
     101,   101,   102,   103,   103,   104,   104,   105,   105,   105,
     106,   106,   106,   107,   108,   108,   108,   108,   109,   109,
     110,   111,   111,   112,   112,   114,   113,   115,   115,   115,
     116,   116,   117,   117,   118,   118,   118,   119,   119,   119,
     119,   119,   119,   119,   120,   121,   122,   122,   122,   123,
     123,   124,   124,   125,   125,   126,   126,   127,   127,   127,
     127,   127,   128,   128,   129,   129,   130,   131,   131,   131,
     131,   131,   132,   132,   132,   132,   132,   132,   133,   133,
     134,   134,   135,   135,   136,   136,   137,   137,   137,   137,
     137,   137,   137,   138,   138,   139,   139,   139,   139,   140,
     140,   140,   141,   141,   141,   142,   142,   142,   142,   142,
     143,   143,   143,   144,   144,   145,   145,   146,   146,   147,
     147,   148,   148,   149,   149,   150,   151,   151,   151,   151,
     151,   151,   151,   152,   152,   153,   154,   154,   155,   155,
     155,   155,   155,   155,   155,   155,   156,   156,   156,   157,
     157,   158,   158,   159,   159,   160,   161,   161,   162,   163,
     163,   164,   165,   166,   166,   167,   167,   168,   168,   169,
     170,   170,   170,   171,   171,   172,   173,   173,   174,   175,
     175,   176,   176,   177,   177,   178,   178,   179,   179,   180,
     181,   182,   183,   184,   185,   185,   185,   185,   185
};

/* YYR2[RULE-NUM] -- Number of symbols on the right-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr2[] =
{
       0,     2,     1,     2,     1,     1,     1,     2,     3,     2,
       2,     1,     2,     1,     2,     2,     2,     2,     2,     2,
       1,     2,     2,     2,     2,     2,     2,     1,     3,     1,
       3,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       4,     4,     1,     1,     2,     4,     4,     2,     1,     1,
       1,     1,     2,     1,     1,     0,     4,     0,     2,     5,
       0,     2,     1,     2,     1,     3,     6,     1,     1,     3,
       4,     3,     3,     3,     1,     2,     0,     4,     3,     1,
       3,     2,     4,     0,     1,     1,     3,     1,     3,     4,
       6,     7,     1,     3,     1,     3,     1,     1,     1,     3,
       3,     4,     1,     2,     2,     3,     4,     4,     0,     1,
       1,     3,     3,     3,     1,     3,     1,     2,     2,     2,
       2,     2,     2,     1,     4,     1,     3,     3,     3,     1,
       3,     3,     1,     3,     3,     1,     3,     3,     3,     3,
       1,     3,     3,     1,     3,     1,     3,     1,     3,     1,
       3,     1,     3,     1,     5,     1,     1,     3,     3,     3,
       3,     3,     3,     3,     2,     3,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     2,     1,     1,     2,     3,
       6,     2,     3,     2,     2,     4,     2,     4,     4,     3,
       2,     1,     1,     1,     2,     1,     1,     2,     1,     1,
       5,     7,     8,     5,     8,     2,     1,     2,     1,     1,
       0,     1,     3,     1,     0,     3,     2,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1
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
#line 1897 "parser.c"
    break;

  case 6: /* external_declaration: ';'  */
#line 266 "parser.y"
                              { (yyval.dummy) = 0; }
#line 1903 "parser.c"
    break;

  case 7: /* declaration: declaration_specifiers ';'  */
#line 270 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 1909 "parser.c"
    break;

  case 8: /* declaration: declaration_specifiers init_declarator_list ';'  */
#line 272 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[-1].sc_stmt); }
#line 1915 "parser.c"
    break;

  case 9: /* declaration: ERROR_SY ';'  */
#line 274 "parser.y"
                              { RecordErrorPos(Cg->tokenLoc); (yyval.sc_stmt) = NULL; }
#line 1921 "parser.c"
    break;

  case 10: /* abstract_declaration: abstract_declaration_specifiers abstract_declarator  */
#line 278 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[0].sc_decl); }
#line 1927 "parser.c"
    break;

  case 11: /* declaration_specifiers: abstract_declaration_specifiers  */
#line 285 "parser.y"
                              { (yyval.sc_type) = (yyvsp[0].sc_type); }
#line 1933 "parser.c"
    break;

  case 12: /* declaration_specifiers: TYPEDEF_SY abstract_declaration_specifiers  */
#line 287 "parser.y"
                              { SetTypeMisc(Cg->tokenLoc, &CurrentDeclTypeSpecs, TYPE_MISC_TYPEDEF); (yyval.sc_type) = (yyvsp[0].sc_type); }
#line 1939 "parser.c"
    break;

  case 13: /* abstract_declaration_specifiers: abstract_declaration_specifiers2  */
#line 292 "parser.y"
                              { (yyval.sc_type) = (yyvsp[0].sc_type); }
#line 1945 "parser.c"
    break;

  case 14: /* abstract_declaration_specifiers: type_qualifier abstract_declaration_specifiers  */
#line 294 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1951 "parser.c"
    break;

  case 15: /* abstract_declaration_specifiers: storage_class abstract_declaration_specifiers  */
#line 296 "parser.y"
                              { SetStorageClass(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1957 "parser.c"
    break;

  case 16: /* abstract_declaration_specifiers: type_domain abstract_declaration_specifiers  */
#line 298 "parser.y"
                              { SetTypeDomain(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1963 "parser.c"
    break;

  case 17: /* abstract_declaration_specifiers: in_out abstract_declaration_specifiers  */
#line 300 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1969 "parser.c"
    break;

  case 18: /* abstract_declaration_specifiers: function_specifier abstract_declaration_specifiers  */
#line 302 "parser.y"
                              { SetTypeMisc(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[-1].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1975 "parser.c"
    break;

  case 19: /* abstract_declaration_specifiers: PACKED_SY abstract_declaration_specifiers  */
#line 304 "parser.y"
                              { SetTypePacked(Cg->tokenLoc, &CurrentDeclTypeSpecs); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1981 "parser.c"
    break;

  case 20: /* abstract_declaration_specifiers2: type_specifier  */
#line 309 "parser.y"
                              { (yyval.sc_type) = *SetDType(&CurrentDeclTypeSpecs, (yyvsp[0].sc_ptype)); }
#line 1987 "parser.c"
    break;

  case 21: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 type_qualifier  */
#line 311 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1993 "parser.c"
    break;

  case 22: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 storage_class  */
#line 313 "parser.y"
                              { SetStorageClass(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 1999 "parser.c"
    break;

  case 23: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 type_domain  */
#line 315 "parser.y"
                              { SetTypeDomain(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2005 "parser.c"
    break;

  case 24: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 in_out  */
#line 317 "parser.y"
                              { SetTypeQualifiers(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2011 "parser.c"
    break;

  case 25: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 function_specifier  */
#line 319 "parser.y"
                              { SetTypeMisc(Cg->tokenLoc, &CurrentDeclTypeSpecs, (yyvsp[0].sc_int)); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2017 "parser.c"
    break;

  case 26: /* abstract_declaration_specifiers2: abstract_declaration_specifiers2 PACKED_SY  */
#line 321 "parser.y"
                              { SetTypePacked(Cg->tokenLoc, &CurrentDeclTypeSpecs); (yyval.sc_type) = CurrentDeclTypeSpecs; }
#line 2023 "parser.c"
    break;

  case 27: /* init_declarator_list: init_declarator  */
#line 325 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2029 "parser.c"
    break;

  case 28: /* init_declarator_list: init_declarator_list ',' init_declarator  */
#line 327 "parser.y"
                              { (yyval.sc_stmt) = AddStmt((yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2035 "parser.c"
    break;

  case 29: /* init_declarator: declarator  */
#line 331 "parser.y"
                              { (yyval.sc_stmt) = Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_decl), NULL); }
#line 2041 "parser.c"
    break;

  case 30: /* init_declarator: declarator '=' initializer  */
#line 333 "parser.y"
                              { (yyval.sc_stmt) = Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[0].sc_expr)); }
#line 2047 "parser.c"
    break;

  case 31: /* type_specifier: INT_SY  */
#line 341 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, INT_SY); }
#line 2053 "parser.c"
    break;

  case 32: /* type_specifier: FLOAT_SY  */
#line 343 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, FLOAT_SY); }
#line 2059 "parser.c"
    break;

  case 33: /* type_specifier: VOID_SY  */
#line 345 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, VOID_SY); }
#line 2065 "parser.c"
    break;

  case 34: /* type_specifier: BOOLEAN_SY  */
#line 347 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, BOOLEAN_SY); }
#line 2071 "parser.c"
    break;

  case 35: /* type_specifier: TEXOBJ_SY  */
#line 349 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, TEXOBJ_SY); }
#line 2077 "parser.c"
    break;

  case 36: /* type_specifier: struct_or_connector_specifier  */
#line 351 "parser.y"
                              { (yyval.sc_ptype) = (yyvsp[0].sc_ptype); }
#line 2083 "parser.c"
    break;

  case 37: /* type_specifier: type_identifier  */
#line 353 "parser.y"
                              { (yyval.sc_ptype) = LookUpTypeSymbol(NULL, (yyvsp[0].sc_ident)); }
#line 2089 "parser.c"
    break;

  case 38: /* type_specifier: error  */
#line 355 "parser.y"
                              { 
                                SemanticParseError(Cg->tokenLoc, ERROR_S_TYPE_NAME_EXPECTED,
                                                   GetAtomString(atable, Cg->mostRecentToken /* yychar */));
                                (yyval.sc_ptype) = UndefinedType;
                              }
#line 2099 "parser.c"
    break;

  case 39: /* type_qualifier: CONST_SY  */
#line 367 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_CONST; }
#line 2105 "parser.c"
    break;

  case 40: /* type_qualifier: ROW_MAJOR_SY  */
#line 369 "parser.y"
                              { (yyval.sc_int) = 0; }
#line 2111 "parser.c"
    break;

  case 41: /* type_qualifier: COLUMN_MAJOR_SY  */
#line 371 "parser.y"
                              { SemanticError(Cg->tokenLoc, ERROR___COLUMN_MAJOR); (yyval.sc_int) = 0; }
#line 2117 "parser.c"
    break;

  case 42: /* type_domain: UNIFORM_SY  */
#line 379 "parser.y"
                              { (yyval.sc_int) = TYPE_DOMAIN_UNIFORM; }
#line 2123 "parser.c"
    break;

  case 43: /* storage_class: STATIC_SY  */
#line 387 "parser.y"
                              { (yyval.sc_int) = (int) SC_STATIC; }
#line 2129 "parser.c"
    break;

  case 44: /* storage_class: EXTERN_SY  */
#line 389 "parser.y"
                              { (yyval.sc_int) = (int) SC_EXTERN; }
#line 2135 "parser.c"
    break;

  case 45: /* function_specifier: INLINE_SY  */
#line 397 "parser.y"
                              { (yyval.sc_int) = TYPE_MISC_INLINE; }
#line 2141 "parser.c"
    break;

  case 46: /* function_specifier: INTERNAL_SY  */
#line 399 "parser.y"
                              { (yyval.sc_int) = TYPE_MISC_INTERNAL; }
#line 2147 "parser.c"
    break;

  case 47: /* in_out: IN_SY  */
#line 407 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_IN; }
#line 2153 "parser.c"
    break;

  case 48: /* in_out: OUT_SY  */
#line 409 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_OUT; }
#line 2159 "parser.c"
    break;

  case 49: /* in_out: INOUT_SY  */
#line 411 "parser.y"
                              { (yyval.sc_int) = TYPE_QUALIFIER_INOUT; }
#line 2165 "parser.c"
    break;

  case 50: /* struct_or_connector_specifier: struct_or_connector_header struct_compound_header struct_declaration_list '}'  */
#line 420 "parser.y"
                              { (yyval.sc_ptype) = SetStructMembers(Cg->tokenLoc, (yyvsp[-3].sc_ptype), PopScope()); CheckImplements(Cg->tokenLoc, (yyval.sc_ptype)); }
#line 2171 "parser.c"
    break;

  case 51: /* struct_or_connector_specifier: untagged_struct_header struct_compound_header struct_declaration_list '}'  */
#line 422 "parser.y"
                              { (yyval.sc_ptype) = SetStructMembers(Cg->tokenLoc, (yyvsp[-3].sc_ptype), PopScope()); }
#line 2177 "parser.c"
    break;

  case 52: /* struct_or_connector_specifier: struct_or_connector_header  */
#line 424 "parser.y"
                              { (yyval.sc_ptype) = (yyvsp[0].sc_ptype); }
#line 2183 "parser.c"
    break;

  case 53: /* struct_compound_header: compound_header  */
#line 428 "parser.y"
                              { /* $0: the struct's header; its members are known (to its methods) at once */
                                CurrentScope->IsStructScope = 1;
                                CurrentScope->structType = (yyvsp[-1].sc_ptype);
                                if ((yyvsp[-1].sc_ptype) && IsCategory((yyvsp[-1].sc_ptype), TYPE_CATEGORY_STRUCT) && !(yyvsp[-1].sc_ptype)->str.members)
                                    (yyvsp[-1].sc_ptype)->str.members = CurrentScope;
                                (yyval.dummy) = (yyvsp[0].dummy); }
#line 2194 "parser.c"
    break;

  case 54: /* struct_or_connector_header: STRUCT_SY struct_identifier  */
#line 438 "parser.y"
                              { (yyval.sc_ptype) = StructHeader(Cg->tokenLoc, CurrentScope, 0, (yyvsp[0].sc_ident)); }
#line 2200 "parser.c"
    break;

  case 55: /* struct_or_connector_header: STRUCT_SY struct_identifier ':' semantics_identifier  */
#line 440 "parser.y"
                              { (yyval.sc_ptype) = StructHeader(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_ident), (yyvsp[-2].sc_ident)); }
#line 2206 "parser.c"
    break;

  case 56: /* struct_or_connector_header: STRUCT_SY struct_identifier ':' type_identifier  */
#line 442 "parser.y"
                              { (yyval.sc_ptype) = ImplementsHeader(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_ident), (yyvsp[-2].sc_ident)); }
#line 2212 "parser.c"
    break;

  case 57: /* struct_or_connector_header: INTERFACE_SY struct_identifier  */
#line 444 "parser.y"
                              { (yyval.sc_ptype) = InterfaceHeader(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_ident)); }
#line 2218 "parser.c"
    break;

  case 60: /* untagged_struct_header: STRUCT_SY  */
#line 452 "parser.y"
                              { (yyval.sc_ptype) = StructHeader(Cg->tokenLoc, CurrentScope, 0, 0); }
#line 2224 "parser.c"
    break;

  case 63: /* struct_declaration: declaration  */
#line 460 "parser.y"
                            { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2230 "parser.c"
    break;

  case 64: /* struct_declaration: function_definition  */
#line 462 "parser.y"
                            { EndMethodDefinition(); (yyval.sc_stmt) = NULL; }
#line 2236 "parser.c"
    break;

  case 65: /* $@1: %empty  */
#line 480 "parser.y"
                              { PushScope(NewScope()); }
#line 2242 "parser.c"
    break;

  case 66: /* annotation: '<' $@1 annotation_decl_list '>'  */
#line 481 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[-1].sc_stmt); PopScope(); }
#line 2248 "parser.c"
    break;

  case 67: /* annotation_decl_list: %empty  */
#line 485 "parser.y"
                              { (yyval.sc_stmt) = 0; }
#line 2254 "parser.c"
    break;

  case 69: /* annotation_decl_list: annotation_decl_list identifier identifier annotation_string ';'  */
#line 488 "parser.y"
                              { StringAnnotation(Cg->tokenLoc, (yyvsp[-3].sc_ident)); (yyval.sc_stmt) = (yyvsp[-4].sc_stmt); }
#line 2260 "parser.c"
    break;

  case 72: /* declarator: semantic_declarator  */
#line 500 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[0].sc_decl); }
#line 2266 "parser.c"
    break;

  case 73: /* declarator: semantic_declarator annotation  */
#line 502 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[-1].sc_decl); }
#line 2272 "parser.c"
    break;

  case 74: /* semantic_declarator: basic_declarator  */
#line 506 "parser.y"
                              { (yyval.sc_decl) = Declarator(Cg->tokenLoc, (yyvsp[0].sc_decl), 0); }
#line 2278 "parser.c"
    break;

  case 75: /* semantic_declarator: basic_declarator ':' semantics_identifier  */
#line 508 "parser.y"
                              { (yyval.sc_decl) = Declarator(Cg->tokenLoc, (yyvsp[-2].sc_decl), (yyvsp[0].sc_ident)); }
#line 2284 "parser.c"
    break;

  case 76: /* semantic_declarator: basic_declarator ':' REGISTER_SY '(' identifier ')'  */
#line 510 "parser.y"
                              { (yyval.sc_decl) = Declarator(Cg->tokenLoc, (yyvsp[-5].sc_decl), RegisterSemantic(Cg->tokenLoc, (yyvsp[-1].sc_ident))); }
#line 2290 "parser.c"
    break;

  case 77: /* basic_declarator: identifier  */
#line 514 "parser.y"
                              { (yyval.sc_decl) = NewDeclNode(Cg->tokenLoc, (yyvsp[0].sc_ident), &CurrentDeclTypeSpecs); }
#line 2296 "parser.c"
    break;

  case 78: /* basic_declarator: TYPEIDENT_SY  */
#line 516 "parser.y"
                              { (yyval.sc_decl) = NewDeclNode(Cg->tokenLoc, (yyvsp[0].sc_ident), &CurrentDeclTypeSpecs); }
#line 2302 "parser.c"
    break;

  case 79: /* basic_declarator: type_identifier COLONCOLON_SY identifier  */
#line 518 "parser.y"
                              { (yyval.sc_decl) = MethodDeclarator(Cg->tokenLoc, (yyvsp[-2].sc_ident), (yyvsp[0].sc_ident)); }
#line 2308 "parser.c"
    break;

  case 80: /* basic_declarator: basic_declarator '[' array_size ']'  */
#line 520 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-3].sc_decl), (yyvsp[-1].sc_int), 0); }
#line 2314 "parser.c"
    break;

  case 81: /* basic_declarator: basic_declarator '[' ']'  */
#line 522 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-2].sc_decl), 0 , 1); }
#line 2320 "parser.c"
    break;

  case 82: /* basic_declarator: function_decl_header parameter_list ')'  */
#line 524 "parser.y"
                              { (yyval.sc_decl) = SetFunTypeParams(CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[-1].sc_decl), (yyvsp[-1].sc_decl)); }
#line 2326 "parser.c"
    break;

  case 83: /* basic_declarator: function_decl_header abstract_parameter_list ')'  */
#line 526 "parser.y"
                              { (yyval.sc_decl) = SetFunTypeParams(CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[-1].sc_decl), NULL); }
#line 2332 "parser.c"
    break;

  case 84: /* array_size: conditional_expression  */
#line 530 "parser.y"
                              { (yyval.sc_int) = ArraySize(Cg->tokenLoc, (yyvsp[0].sc_expr)); }
#line 2338 "parser.c"
    break;

  case 85: /* function_decl_header: basic_declarator '('  */
#line 534 "parser.y"
                              { (yyval.sc_decl) = FunctionDeclHeader(&(yyvsp[-1].sc_decl)->loc, CurrentScope, (yyvsp[-1].sc_decl)); }
#line 2344 "parser.c"
    break;

  case 86: /* abstract_declarator: %empty  */
#line 538 "parser.y"
                              { (yyval.sc_decl) = NewDeclNode(Cg->tokenLoc, 0, &CurrentDeclTypeSpecs); }
#line 2350 "parser.c"
    break;

  case 87: /* abstract_declarator: abstract_declarator '[' array_size ']'  */
#line 540 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-3].sc_decl), (yyvsp[-1].sc_int), 0); }
#line 2356 "parser.c"
    break;

  case 88: /* abstract_declarator: abstract_declarator '[' ']'  */
#line 542 "parser.y"
                              { (yyval.sc_decl) = Array_Declarator(Cg->tokenLoc, (yyvsp[-2].sc_decl), 0 , 1); }
#line 2362 "parser.c"
    break;

  case 89: /* parameter_list: parameter_declaration  */
#line 559 "parser.y"
                              { (yyval.sc_decl) = (yyvsp[0].sc_decl); }
#line 2368 "parser.c"
    break;

  case 90: /* parameter_list: parameter_list ',' parameter_declaration  */
#line 561 "parser.y"
                              { (yyval.sc_decl) = AddDecl((yyvsp[-2].sc_decl), (yyvsp[0].sc_decl)); }
#line 2374 "parser.c"
    break;

  case 91: /* parameter_declaration: declaration_specifiers declarator  */
#line 565 "parser.y"
                              { (yyval.sc_decl) = Param_Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[0].sc_decl), NULL); }
#line 2380 "parser.c"
    break;

  case 92: /* parameter_declaration: declaration_specifiers declarator '=' initializer  */
#line 567 "parser.y"
                              { (yyval.sc_decl) = Param_Init_Declarator(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[0].sc_expr)); }
#line 2386 "parser.c"
    break;

  case 93: /* abstract_parameter_list: %empty  */
#line 571 "parser.y"
                              { (yyval.sc_decl) = NULL; }
#line 2392 "parser.c"
    break;

  case 95: /* non_empty_abstract_parameter_list: abstract_declaration  */
#line 576 "parser.y"
                              {
                                if (IsVoid(&(yyvsp[0].sc_decl)->type.type))
                                    CurrentScope->HasVoidParameter = 1;
                                (yyval.sc_decl) = (yyvsp[0].sc_decl);
                              }
#line 2402 "parser.c"
    break;

  case 96: /* non_empty_abstract_parameter_list: non_empty_abstract_parameter_list ',' abstract_declaration  */
#line 582 "parser.y"
                              {
                                if (CurrentScope->HasVoidParameter || IsVoid(&(yyvsp[-2].sc_decl)->type.type)) {
                                    SemanticError(Cg->tokenLoc, ERROR___VOID_NOT_ONLY_PARAM);
                                }
                                (yyval.sc_decl) = AddDecl((yyvsp[-2].sc_decl), (yyvsp[0].sc_decl));
                              }
#line 2413 "parser.c"
    break;

  case 97: /* initializer: expression  */
#line 595 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[0].sc_expr)); }
#line 2419 "parser.c"
    break;

  case 98: /* initializer: '{' initializer_list '}'  */
#line 597 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[-1].sc_expr)); }
#line 2425 "parser.c"
    break;

  case 99: /* initializer: '{' initializer_list ',' '}'  */
#line 599 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[-2].sc_expr)); }
#line 2431 "parser.c"
    break;

  case 100: /* initializer: type_specifier '[' ']' '(' initializer_list ')'  */
#line 601 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[-1].sc_expr)); }
#line 2437 "parser.c"
    break;

  case 101: /* initializer: type_specifier '[' INTCONST_SY ']' '(' initializer_list ')'  */
#line 603 "parser.y"
                              { (yyval.sc_expr) = Initializer(Cg->tokenLoc, (yyvsp[-1].sc_expr)); }
#line 2443 "parser.c"
    break;

  case 102: /* initializer_list: initializer  */
#line 607 "parser.y"
                              { (yyval.sc_expr) = InitializerList(Cg->tokenLoc, (yyvsp[0].sc_expr), NULL); }
#line 2449 "parser.c"
    break;

  case 103: /* initializer_list: initializer_list ',' initializer  */
#line 609 "parser.y"
                              { (yyval.sc_expr) = InitializerList(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2455 "parser.c"
    break;

  case 104: /* variable: basic_variable  */
#line 621 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[0].sc_expr); }
#line 2461 "parser.c"
    break;

  case 105: /* variable: scope_identifier COLONCOLON_SY basic_variable  */
#line 623 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[0].sc_expr); }
#line 2467 "parser.c"
    break;

  case 106: /* basic_variable: variable_identifier  */
#line 627 "parser.y"
                              { (yyval.sc_expr) = BasicVariable(Cg->tokenLoc, (yyvsp[0].sc_ident)); }
#line 2473 "parser.c"
    break;

  case 109: /* primary_expression: '(' expression ')'  */
#line 637 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[-1].sc_expr); }
#line 2479 "parser.c"
    break;

  case 110: /* primary_expression: '(' comma_expression ')'  */
#line 639 "parser.y"
                              { (yyval.sc_expr) = (yyvsp[-1].sc_expr); }
#line 2485 "parser.c"
    break;

  case 111: /* primary_expression: type_specifier '(' expression_list ')'  */
#line 641 "parser.y"
                              { (yyval.sc_expr) = NewVectorConstructor(Cg->tokenLoc, (yyvsp[-3].sc_ptype), (yyvsp[-1].sc_expr)); }
#line 2491 "parser.c"
    break;

  case 113: /* postfix_expression: postfix_expression PLUSPLUS_SY  */
#line 650 "parser.y"
                              { (yyval.sc_expr) = NewIncDecOperator(POSTINC_OP, (yyvsp[-1].sc_expr)); }
#line 2497 "parser.c"
    break;

  case 114: /* postfix_expression: postfix_expression MINUSMINUS_SY  */
#line 652 "parser.y"
                              { (yyval.sc_expr) = NewIncDecOperator(POSTDEC_OP, (yyvsp[-1].sc_expr)); }
#line 2503 "parser.c"
    break;

  case 115: /* postfix_expression: postfix_expression '.' member_identifier  */
#line 654 "parser.y"
                              { (yyval.sc_expr) = NewMemberSelectorOrSwizzleOrWriteMaskOperator(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_ident)); }
#line 2509 "parser.c"
    break;

  case 116: /* postfix_expression: postfix_expression '[' expression ']'  */
#line 656 "parser.y"
                              { (yyval.sc_expr) = NewIndexOperator(Cg->tokenLoc, (yyvsp[-3].sc_expr), (yyvsp[-1].sc_expr)); }
#line 2515 "parser.c"
    break;

  case 117: /* postfix_expression: postfix_expression '(' actual_argument_list ')'  */
#line 658 "parser.y"
                              { (yyval.sc_expr) = NewFunctionCallOperator(Cg->tokenLoc, (yyvsp[-3].sc_expr), (yyvsp[-1].sc_expr)); }
#line 2521 "parser.c"
    break;

  case 118: /* actual_argument_list: %empty  */
#line 662 "parser.y"
                                { (yyval.sc_expr) = NULL; }
#line 2527 "parser.c"
    break;

  case 120: /* non_empty_argument_list: expression  */
#line 667 "parser.y"
                              { (yyval.sc_expr) = ArgumentList(Cg->tokenLoc, NULL, (yyvsp[0].sc_expr)); }
#line 2533 "parser.c"
    break;

  case 121: /* non_empty_argument_list: non_empty_argument_list ',' expression  */
#line 669 "parser.y"
                              { (yyval.sc_expr) = ArgumentList(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2539 "parser.c"
    break;

  case 122: /* comma_expression: expression ',' expression  */
#line 674 "parser.y"
                              { (yyval.sc_expr) = NewCommaOperator(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2545 "parser.c"
    break;

  case 123: /* comma_expression: comma_expression ',' expression  */
#line 676 "parser.y"
                              { (yyval.sc_expr) = NewCommaOperator(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2551 "parser.c"
    break;

  case 124: /* expression_list: expression  */
#line 680 "parser.y"
                              { (yyval.sc_expr) = ExpressionList(Cg->tokenLoc, NULL, (yyvsp[0].sc_expr)); }
#line 2557 "parser.c"
    break;

  case 125: /* expression_list: expression_list ',' expression  */
#line 682 "parser.y"
                              { (yyval.sc_expr) = ExpressionList(Cg->tokenLoc, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2563 "parser.c"
    break;

  case 127: /* unary_expression: PLUSPLUS_SY unary_expression  */
#line 691 "parser.y"
                              { (yyval.sc_expr) = NewIncDecOperator(PREINC_OP, (yyvsp[0].sc_expr)); }
#line 2569 "parser.c"
    break;

  case 128: /* unary_expression: MINUSMINUS_SY unary_expression  */
#line 693 "parser.y"
                              { (yyval.sc_expr) = NewIncDecOperator(PREDEC_OP, (yyvsp[0].sc_expr)); }
#line 2575 "parser.c"
    break;

  case 129: /* unary_expression: '+' unary_expression  */
#line 695 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, POS_OP, '+', (yyvsp[0].sc_expr), 0); }
#line 2581 "parser.c"
    break;

  case 130: /* unary_expression: '-' unary_expression  */
#line 697 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, NEG_OP, '-', (yyvsp[0].sc_expr), 0); }
#line 2587 "parser.c"
    break;

  case 131: /* unary_expression: '!' unary_expression  */
#line 699 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, BNOT_OP, '!', (yyvsp[0].sc_expr), 0); }
#line 2593 "parser.c"
    break;

  case 132: /* unary_expression: '~' unary_expression  */
#line 701 "parser.y"
                              { (yyval.sc_expr) = NewUnaryOperator(Cg->tokenLoc, NOT_OP, '~', (yyvsp[0].sc_expr), 1); }
#line 2599 "parser.c"
    break;

  case 134: /* cast_expression: '(' abstract_declaration ')' cast_expression  */
#line 713 "parser.y"
                              { (yyval.sc_expr) = NewCastOperator(Cg->tokenLoc, (yyvsp[0].sc_expr), GetTypePointer(&(yyvsp[-2].sc_decl)->loc, &(yyvsp[-2].sc_decl)->type)); }
#line 2605 "parser.c"
    break;

  case 136: /* multiplicative_expression: multiplicative_expression '*' cast_expression  */
#line 722 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, MUL_OP, '*', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2611 "parser.c"
    break;

  case 137: /* multiplicative_expression: multiplicative_expression '/' cast_expression  */
#line 724 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, DIV_OP, '/', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2617 "parser.c"
    break;

  case 138: /* multiplicative_expression: multiplicative_expression '%' cast_expression  */
#line 726 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, MOD_OP, '%', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2623 "parser.c"
    break;

  case 140: /* additive_expression: additive_expression '+' multiplicative_expression  */
#line 735 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, ADD_OP, '+', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2629 "parser.c"
    break;

  case 141: /* additive_expression: additive_expression '-' multiplicative_expression  */
#line 737 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, SUB_OP, '-', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 0); }
#line 2635 "parser.c"
    break;

  case 143: /* shift_expression: shift_expression LL_SY additive_expression  */
#line 746 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, SHL_OP, LL_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2641 "parser.c"
    break;

  case 144: /* shift_expression: shift_expression GG_SY additive_expression  */
#line 748 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, SHR_OP, GG_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2647 "parser.c"
    break;

  case 146: /* relational_expression: relational_expression '<' shift_expression  */
#line 757 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, LT_OP, '<', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2653 "parser.c"
    break;

  case 147: /* relational_expression: relational_expression '>' shift_expression  */
#line 759 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, GT_OP, '>', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2659 "parser.c"
    break;

  case 148: /* relational_expression: relational_expression LE_SY shift_expression  */
#line 761 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, LE_OP, LE_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2665 "parser.c"
    break;

  case 149: /* relational_expression: relational_expression GE_SY shift_expression  */
#line 763 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, GE_OP, GE_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2671 "parser.c"
    break;

  case 151: /* equality_expression: equality_expression EQ_SY relational_expression  */
#line 772 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, EQ_OP, EQ_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2677 "parser.c"
    break;

  case 152: /* equality_expression: equality_expression NE_SY relational_expression  */
#line 774 "parser.y"
                              { (yyval.sc_expr) = NewBinaryComparisonOperator(Cg->tokenLoc, NE_OP, NE_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2683 "parser.c"
    break;

  case 154: /* AND_expression: AND_expression '&' equality_expression  */
#line 783 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, AND_OP, '&', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2689 "parser.c"
    break;

  case 156: /* exclusive_OR_expression: exclusive_OR_expression '^' AND_expression  */
#line 792 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, XOR_OP, '^', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2695 "parser.c"
    break;

  case 158: /* inclusive_OR_expression: inclusive_OR_expression '|' exclusive_OR_expression  */
#line 801 "parser.y"
                              { (yyval.sc_expr) = NewBinaryOperator(Cg->tokenLoc, OR_OP, '|', (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr), 1); }
#line 2701 "parser.c"
    break;

  case 160: /* logical_AND_expression: logical_AND_expression AND_SY inclusive_OR_expression  */
#line 810 "parser.y"
                              { (yyval.sc_expr) = NewBinaryBooleanOperator(Cg->tokenLoc, BAND_OP, AND_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2707 "parser.c"
    break;

  case 162: /* logical_OR_expression: logical_OR_expression OR_SY logical_AND_expression  */
#line 819 "parser.y"
                              { (yyval.sc_expr) = NewBinaryBooleanOperator(Cg->tokenLoc, BOR_OP, OR_SY, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2713 "parser.c"
    break;

  case 164: /* conditional_expression: conditional_test '?' expression ':' conditional_expression  */
#line 828 "parser.y"
                              { (yyval.sc_expr) = NewConditionalOperator(Cg->tokenLoc, (yyvsp[-4].sc_expr), (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2719 "parser.c"
    break;

  case 165: /* conditional_test: logical_OR_expression  */
#line 832 "parser.y"
                              {  (yyval.sc_expr) = CheckBooleanExpr(Cg->tokenLoc, (yyvsp[0].sc_expr), 1); }
#line 2725 "parser.c"
    break;

  case 167: /* expression: postfix_expression '=' expression  */
#line 841 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGN_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2731 "parser.c"
    break;

  case 168: /* expression: postfix_expression ASSIGNMINUS_SY expression  */
#line 843 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNMINUS_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2737 "parser.c"
    break;

  case 169: /* expression: postfix_expression ASSIGNMOD_SY expression  */
#line 845 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNMOD_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2743 "parser.c"
    break;

  case 170: /* expression: postfix_expression ASSIGNPLUS_SY expression  */
#line 847 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNPLUS_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2749 "parser.c"
    break;

  case 171: /* expression: postfix_expression ASSIGNSLASH_SY expression  */
#line 849 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNSLASH_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2755 "parser.c"
    break;

  case 172: /* expression: postfix_expression ASSIGNSTAR_SY expression  */
#line 851 "parser.y"
                              { (yyval.sc_expr) = NewAssignmentExpr(Cg->tokenLoc, ASSIGNSTAR_OP, (yyvsp[-2].sc_expr), (yyvsp[0].sc_expr)); }
#line 2761 "parser.c"
    break;

  case 173: /* function_definition: function_definition_header block_item_list '}'  */
#line 859 "parser.y"
                              { DefineFunction(Cg->tokenLoc, CurrentScope, (yyvsp[-2].sc_decl), (yyvsp[-1].sc_stmt)); PopScope(); }
#line 2767 "parser.c"
    break;

  case 174: /* function_definition: function_definition_header '}'  */
#line 861 "parser.y"
                              { DefineFunction(Cg->tokenLoc, CurrentScope, (yyvsp[-1].sc_decl), NULL); PopScope(); }
#line 2773 "parser.c"
    break;

  case 175: /* function_definition_header: declaration_specifiers declarator '{'  */
#line 865 "parser.y"
                              { (yyval.sc_decl) = Function_Definition_Header(Cg->tokenLoc, (yyvsp[-1].sc_decl)); }
#line 2779 "parser.c"
    break;

  case 185: /* balanced_statement: statement_attribute balanced_statement  */
#line 884 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2785 "parser.c"
    break;

  case 188: /* dangling_statement: statement_attribute dangling_statement  */
#line 890 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2791 "parser.c"
    break;

  case 191: /* discard_statement: DISCARD_SY ';'  */
#line 903 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewDiscardStmt(Cg->tokenLoc, NULL); }
#line 2797 "parser.c"
    break;

  case 192: /* discard_statement: DISCARD_SY expression ';'  */
#line 905 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewDiscardStmt(Cg->tokenLoc, CheckBooleanExpr(Cg->tokenLoc, (yyvsp[-1].sc_expr), 1)); }
#line 2803 "parser.c"
    break;

  case 193: /* jump_statement: BREAK_SY ';'  */
#line 913 "parser.y"
                              { (yyval.sc_stmt) = NewJumpStmt(Cg->tokenLoc, BREAK_STMT); }
#line 2809 "parser.c"
    break;

  case 194: /* jump_statement: CONTINUE_SY ';'  */
#line 915 "parser.y"
                              { (yyval.sc_stmt) = NewJumpStmt(Cg->tokenLoc, CONTINUE_STMT); }
#line 2815 "parser.c"
    break;

  case 195: /* if_statement: if_header balanced_statement ELSE_SY balanced_statement  */
#line 923 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) SetThenElseStmts(Cg->tokenLoc, (yyvsp[-3].sc_stmt), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2821 "parser.c"
    break;

  case 196: /* dangling_if: if_header statement  */
#line 927 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) SetThenElseStmts(Cg->tokenLoc, (yyvsp[-1].sc_stmt), (yyvsp[0].sc_stmt), NULL); }
#line 2827 "parser.c"
    break;

  case 197: /* dangling_if: if_header balanced_statement ELSE_SY dangling_statement  */
#line 929 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) SetThenElseStmts(Cg->tokenLoc, (yyvsp[-3].sc_stmt), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2833 "parser.c"
    break;

  case 198: /* if_header: IF_SY '(' boolean_scalar_expression ')'  */
#line 933 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewIfStmt(Cg->tokenLoc, (yyvsp[-1].sc_expr), NULL, NULL); ; }
#line 2839 "parser.c"
    break;

  case 199: /* compound_statement: compound_header block_item_list compound_tail  */
#line 941 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewBlockStmt(Cg->tokenLoc, (yyvsp[-1].sc_stmt)); }
#line 2845 "parser.c"
    break;

  case 200: /* compound_statement: compound_header compound_tail  */
#line 943 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 2851 "parser.c"
    break;

  case 201: /* compound_header: '{'  */
#line 947 "parser.y"
                              { PushScope(NewScope()); CurrentScope->funindex = NextFunctionIndex; }
#line 2857 "parser.c"
    break;

  case 202: /* compound_tail: '}'  */
#line 951 "parser.y"
                              {
                                if (Cg->options.DumpParseTree)
                                    PrintScopeDeclarations();
                                PopScope();
                              }
#line 2867 "parser.c"
    break;

  case 204: /* block_item_list: block_item_list block_item  */
#line 960 "parser.y"
                              { (yyval.sc_stmt) = AddStmt((yyvsp[-1].sc_stmt), (yyvsp[0].sc_stmt)); }
#line 2873 "parser.c"
    break;

  case 206: /* block_item: statement  */
#line 965 "parser.y"
                              { (yyval.sc_stmt) = CheckStmt((yyvsp[0].sc_stmt)); }
#line 2879 "parser.c"
    break;

  case 207: /* expression_statement: for_expression ';'  */
#line 973 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[-1].sc_stmt) && (yyvsp[-1].sc_stmt)->exprst.next ? (stmt *) NewBlockStmt(Cg->tokenLoc, (yyvsp[-1].sc_stmt)) : (yyvsp[-1].sc_stmt); }
#line 2885 "parser.c"
    break;

  case 208: /* expression_statement: ';'  */
#line 975 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 2891 "parser.c"
    break;

  case 209: /* expression_statement2: expression  */
#line 979 "parser.y"
                              { (yyval.sc_stmt) = ExpressionStmt(Cg->tokenLoc, (yyvsp[0].sc_expr)); }
#line 2897 "parser.c"
    break;

  case 210: /* iteration_statement: WHILE_SY '(' boolean_scalar_expression ')' balanced_statement  */
#line 987 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, WHILE_STMT, NULL, (yyvsp[-2].sc_expr), NULL, (yyvsp[0].sc_stmt)); }
#line 2903 "parser.c"
    break;

  case 211: /* iteration_statement: DO_SY statement WHILE_SY '(' boolean_scalar_expression ')' ';'  */
#line 989 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, DO_STMT, NULL, (yyvsp[-2].sc_expr), NULL, (yyvsp[-5].sc_stmt)); }
#line 2909 "parser.c"
    break;

  case 212: /* iteration_statement: for_header for_init_opt ';' boolean_expression_opt ';' for_expression_opt ')' balanced_statement  */
#line 991 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, FOR_STMT, (yyvsp[-6].sc_stmt), (yyvsp[-4].sc_expr), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); PopScope(); }
#line 2915 "parser.c"
    break;

  case 213: /* dangling_iteration: WHILE_SY '(' boolean_scalar_expression ')' dangling_statement  */
#line 995 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, WHILE_STMT, NULL, (yyvsp[-2].sc_expr), NULL, (yyvsp[0].sc_stmt)); }
#line 2921 "parser.c"
    break;

  case 214: /* dangling_iteration: for_header for_init_opt ';' boolean_expression_opt ';' for_expression_opt ')' dangling_statement  */
#line 997 "parser.y"
                              { (yyval.sc_stmt) = NewLoopStmt(Cg->tokenLoc, FOR_STMT, (yyvsp[-6].sc_stmt), (yyvsp[-4].sc_expr), (yyvsp[-2].sc_stmt), (yyvsp[0].sc_stmt)); PopScope(); }
#line 2927 "parser.c"
    break;

  case 215: /* for_header: FOR_SY '('  */
#line 1002 "parser.y"
                              { PushScope(NewScope()); CurrentScope->funindex = NextFunctionIndex; (yyval.dummy) = 0; }
#line 2933 "parser.c"
    break;

  case 217: /* for_init_opt: declaration_specifiers init_declarator_list  */
#line 1007 "parser.y"
                              { (yyval.sc_stmt) = (yyvsp[0].sc_stmt); }
#line 2939 "parser.c"
    break;

  case 218: /* boolean_scalar_expression: expression  */
#line 1012 "parser.y"
                              {  (yyval.sc_expr) = CheckBooleanExpr(Cg->tokenLoc, (yyvsp[0].sc_expr), 0); }
#line 2945 "parser.c"
    break;

  case 220: /* for_expression_opt: %empty  */
#line 1017 "parser.y"
                              { (yyval.sc_stmt) = NULL; }
#line 2951 "parser.c"
    break;

  case 222: /* for_expression: for_expression ',' expression_statement2  */
#line 1022 "parser.y"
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
#line 2967 "parser.c"
    break;

  case 224: /* boolean_expression_opt: %empty  */
#line 1037 "parser.y"
                              { (yyval.sc_expr) = NULL; }
#line 2973 "parser.c"
    break;

  case 225: /* return_statement: RETURN_SY expression ';'  */
#line 1045 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewReturnStmt(Cg->tokenLoc, CurrentScope, (yyvsp[-1].sc_expr)); }
#line 2979 "parser.c"
    break;

  case 226: /* return_statement: RETURN_SY ';'  */
#line 1047 "parser.y"
                              { (yyval.sc_stmt) = (stmt *) NewReturnStmt(Cg->tokenLoc, CurrentScope, NULL); }
#line 2985 "parser.c"
    break;

  case 234: /* constant: INTCONST_SY  */
#line 1074 "parser.y"
                              { (yyval.sc_expr) = (expr *) NewIConstNode(ICONST_OP, (yyvsp[0].sc_int), TYPE_BASE_CINT); }
#line 2991 "parser.c"
    break;

  case 235: /* constant: CFLOATCONST_SY  */
#line 1076 "parser.y"
                              { int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, ' ');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 2999 "parser.c"
    break;

  case 236: /* constant: FLOATCONST_SY  */
#line 1080 "parser.y"
                              { int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, 'f');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 3007 "parser.c"
    break;

  case 237: /* constant: FLOATHCONST_SY  */
#line 1084 "parser.y"
                              { int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, 'h');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 3015 "parser.c"
    break;

  case 238: /* constant: FLOATXCONST_SY  */
#line 1088 "parser.y"
                              {int base = Cg->theHAL->GetFloatSuffixBase(Cg->tokenLoc, 'x');
                                (yyval.sc_expr) = (expr *) NewFConstNode(FCONST_OP, (yyvsp[0].sc_fval), base);
                              }
#line 3023 "parser.c"
    break;


#line 3027 "parser.c"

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

#line 1104 "parser.y"


