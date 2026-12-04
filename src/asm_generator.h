#ifndef ASM_GENERATOR_H
#define ASM_GENERATOR_H
#include <vector>
#include <string>
#include <unordered_map>
#include <iostream>
//==============================================================================
/*
  OVERVIEW:
  
  lowers IR code read into buffer vector "file_content"
  
  
*/
//==============================================================================

//==============================================================================
/*
  TODO:
  [x] stack / offset
  [x] functions
  [x] arithmetic
  [x] booleans
  
  CLEANUP / OPTIMIZATION:
  [] 
*/
//==============================================================================
class ASM_generator
{
 public:
	ASM_generator() {}
	
	inline void run();
	inline void read_file(const std::string f);
	inline void to_file(const std::string f);
	
 private:
	
	//IR line handlers + frame handling
	//most of these functions are similar to ones lowering C to IR
	
	//FUNCTION f(t1, t2)
	inline std::string func(const std::string s);
	
	//END -> ret_(func name) label + epilogue
	inline std::string end(const std::string s);
	
	//args into a0, a1, aN, jal, a0 into dest slot
	inline std::string call(const std::string s);
	
	//t1 := - t2
	inline std::string neg(const std::string s);
	
	//temp -> stack offset
	inline std::string offset(const std::string t);
	
	//highest temp found in frame sets offset distance from s0 on stack
	//8 + 4 * N, N is the highest temp num found in function 
	//t1 = 8 + 4 * 1 = 12, round up to 16 for RISC convention on sp alignment
	inline unsigned int frame(const size_t i);
	
	//loads operand s into register reg
	//operand -> li for a literal
	//operand -> lw from offset for a temp
	inline std::string atom(const std::string reg, const std::string s);

	//IR label -> function-prefixed asm label
	//l1 in func -> l1_(func name)
	//IR labels restart at l1 in every function, otherwise labels are global
	inline std::string lname(const std::string l);

	//splits an IR line on whitespace, t[0] is the first token
	inline std::vector< std::string > split(const std::string s);

	//list of args in a CALL
	inline std::vector< std::string > args(const std::string s);

	//for a line starting with a temp
	//t1 := t2 op t3 returns "" for print/read since they write to output
	inline std::string reg(const std::string s);

	//creates stub label and jump to enter main before other instructions are read
	inline void enter();
	inline void exit();
	
	inline std::vector< std::string > lower(const std::string s);
	inline std::string assign(const std::string s);
	inline std::string jump(const std::string s);
	inline std::string label(const std::string s);
	
	inline std::string binop(const std::string s);
	//IF t1 relop t2 THEN l1 ELSE l2 -> branch on relop to a local label that
	//jumps to the THEN label
	inline std::string boolop(const std::string s);
	
	inline std::string load(const std::string s);
	inline std::string la(const std::string s);
	inline std::string li(const std::string s);
	inline std::string lui(const std::string s);
	inline std::string ecall(const std::string s);
	inline std::string ret(const std::string s);
	inline std::string jal(const std::string s);
	inline std::string jr(const std::string s);
	inline std::string mv(const std::string s);

	//arithmetic
	//binop loads lhs into t0 and rhs into t1 first,
	//s is the destination register
	inline std::string add(const std::string s);
	inline std::string sub(const std::string s);
	inline std::string mul(const std::string s);
	inline std::string div(const std::string s);
	inline std::string rem(const std::string s);
	//addi, li, lw, sw take the full operand list
	inline std::string addi(const std::string s);
		
	//branching control
	inline std::string beq(const std::string s);
	inline std::string bne(const std::string s);
	inline std::string bgt(const std::string s);
	inline std::string bge(const std::string s);
	inline std::string bgtz(const std::string s);
	inline std::string blt(const std::string s);
	inline std::string ble(const std::string s);
	inline std::string bltz(const std::string s);
	
	inline std::string slt(const std::string s);
	
	inline std::string lw(const std::string s);
	inline std::string sw(const std::string s);
		
	//t1 := CALL read()
	inline void read(const std::string s);
	
	//t2 := CALL print(t1)
	//also prints a newline
	inline void print(const std::string s);

	//stores a label and its memory location
	std::unordered_map< std::string, unsigned int > data;

	std::vector< std::string > output;
	unsigned int position = 1;
	std::vector< std::string > file_content;

	//current functions name and frame size
	std::string fname;
	};
#endif
