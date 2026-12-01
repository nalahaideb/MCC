#ifndef LEXER_H
#define LEXER_H
#include <iostream>
#include "constants.h"
#include "error.h"
#include "helper.h"
#include "token.h"
#include <vector>

//==============================================================================
/*
  OVERVIEW:
  - each function does its own designated task, "consuming" chars that match it
  - they return the modified input to "lex()"
  - "lex()" handles the type deduction based off character
  - "lex()" will call the correct function to consume characters from the input
  - "lex()" collects output tokens as strings in a vector for file printing
  - "lex_keyword()" consumes valid TYPE symbols, takes precedence over lex_var()
  - "lex_var()" consumes valid IDENT symbols
  - "lex_num()" consumes valid NUM symbols (float, int, double, etc)
  - "lex_op()" consumes valid OPR symbols (==, !, *, ++, etc)
*/
//==============================================================================

//==============================================================================
/*
  TODO:
  [x] lex vars
  [/] lex int/floats
  [] lex sci notat floats (1E42, 42e10, -1.24e5, etc)
  [x] replace current string return values with token return values
  [x] add support for extended assignment ops (-=, *=, ++, etc)
  [x] lex with / without spaces
  [x] strip comments
  [x] lex tokens into vectors based on line
  [x] block comments keep track of line count
  [x] tag tokens with type instead of recomputing when placed in "tokens"
  [x] read input from file
  [x] output tokens vector to file
  [x] fix single-comment lexer throwing an error when 'EOF' reached before '\n'
  [x] fix unary operator matching first, switch to longest match
  [x] arg passing for file via flags (i.e. "mcc --tokens.mc")
  [x] switch line read to sstream buffer file content read
  [x] run tests
  
  CLEANUP / OPTIMIZATION:
  [] probably dont need to actually "consume" the string, doing substr is expensive
  [] im leaving ';' in the TYPE function as a standalone, idk where to put it atm
  [] organize symbol checks into sets (?)
  [] make choosing lex function for "lex()" more efficient (with bits?)
  [] template / generalize functions, lots of duplicate code atm (block comm / braces)
  [] make variables more explicit (length or # of lines can never be negative, make them size_t, etc)
*/
//==============================================================================

class Lexer
{
public:
	Lexer() {}
	
	//comments
	inline std::vector< std::pair< std::string, token > > lex();
	inline void read_file(const std::string file);
	inline void to_file();
private:
	inline void assign_tape(const std::string s)
	{ tape = s; }

	//operations on input tape
	inline void block_comment_lexer(std::string & input, int & line_ct);
	inline void single_comment_lexer(std::string & input);
    inline int TYPE(const int c);
	inline int lex_opr_helper(const char c, bool flag);
	inline token lex_var(std::string & input);
	inline token lex_opr(std::string & input);
	inline token lex_num(std::string & input);
	inline token select_token(const char c_, int & line_ct);

	//hashtables / sets
    constexpr static const auto * tok_key = &keyword_map;
    constexpr static const auto * tok_op = &operators;
	constexpr static const auto * single_op_ = &single_op;

	//return vector based on line, str = line num, token = lexed str token
	std::vector< std::pair< std::string, token > > tokens;

	//copy of input
	std::string tape;

	//file name copy
	std::string file_name;
};

#endif

