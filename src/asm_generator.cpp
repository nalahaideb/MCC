#include "asm_generator.h"
#include "error.h"
#include <sstream>
#include <fstream>

//picks the handler for one IR line based off its first token, same layout
//as IR_interpreter::decide then lowers IR code into RISC-V 
std::vector< std::string > ASM_generator::lower(const std::string s)
{
	std::vector< std::string > out;

	const std::vector< std::string > t = split(s);
	if (t.empty())
		return out;
	const std::string & tok = t[0];

	if (tok == "FUNCTION") //function header
		out.push_back(func(s));
	else if (tok == "END") //function end
		out.push_back(end(s));
	else if (tok == "LABEL") //label
		out.push_back(label(s));
	else if (tok == "GOTO") //jump
		out.push_back(jump(s));
	else if (tok[0] == 't') //register
	{
		const std::string r = reg(s);
		if (r != "") //print/read already wrote to output
			out.push_back(r);
	}
	else if (tok == "IF") //conditional
		out.push_back(boolop(s));
	else if (tok == "RETURN") //return
		out.push_back(ret(s));
	else
		throw Error("[lower]: ERROR: no match for \"" + tok + "\"");

	return out;
}

//splits on whitespace
std::vector< std::string > ASM_generator::split(const std::string s)
{
	std::vector< std::string > t;
	std::istringstream in(s);
	for (std::string w; in >> w;)
		t.push_back(w);
	return t;
}

//returns based off arg count and specific args in list 
std::string ASM_generator::reg(const std::string s)
{
	const std::vector< std::string > t = split(s);
	if (t.size() < 3 || t[1] != ":=")
		throw Error("[reg]: ERROR: malformed assignment \""
					+ s + "\"");
	if (t[2] == "CALL") //functions
	{
		const std::string f = t.size() > 3 ? t[3].substr(0, t[3].find('(')) : "";
		//builtins
		if (f == "print")
			print(s);
		else if (f == "read")
			read(s);
		else //user defined function
			return call(s);
		return "";
	}
	if (t.size() == 3) //direct assignment
		return assign(s);
	if (t.size() == 4) //negation
		return neg(s);
	if (t.size() == 5) //binary operator
		return binop(s);
	throw Error("[reg]: ERROR: malformed assignment \"" + s + "\"");
}

//t1 := CALL read()
void ASM_generator::read(const std::string s)
{
	const std::string dest = s.substr(0, s.find(' '));
	output.push_back("\tli a7, 5");
	output.push_back("\tecall");
	output.push_back("\tsw a0, " + offset(dest));
}

//t2 := CALL print(t1)
void ASM_generator::print(const std::string s)
{
	const size_t open = s.find('('), close = s.rfind(')');
	if (open == std::string::npos || close == std::string::npos || close <= open + 1)
		throw Error("[print]: ERROR: print takes one argument \"" + s + "\"");
	const std::string a = s.substr(open + 1, close - open - 1);

	output.push_back(atom("a0", a));
	output.push_back("\tli a7, 1");
	output.push_back("\tecall");
	//prints a newline
	output.push_back("\tli a0, 10");
	output.push_back("\tli a7, 11");
	output.push_back("\tecall");
}

//==================================================================
//                 CONTROL FLOW
//==================================================================

//l1 -> fn_(func name)_l1
//fname holds the current funcs orignal name
std::string ASM_generator::lname(const std::string l)
{
	return "fn_" + fname + "_" + l;
}

//LABEL l1 -> fn_label_l1:
std::string ASM_generator::label(const std::string s)
{
	return lname(s.substr(s.find(' ') + 1)) + ":";
}

//GOTO l1 -> j fn_label_l1
std::string ASM_generator::jump(const std::string s)
{
	return "\tj " + lname(s.substr(s.find(' ') + 1));
}

//IF t1 relop t2 THEN l1 ELSE l2
//loads lhs into t0 + rhs into t1, branches to the THEN label on the relop,
//falls through to a jump to the ELSE label
std::string ASM_generator::boolop(const std::string s)
{
	const std::vector< std::string > t = split(s);
	if (t.size() != 8 || t[4] != "THEN" || t[6] != "ELSE")
		throw Error("[boolop]: ERROR: malformed conditional \"" + s + "\"");

	const std::string & op = t[2];
	const std::string lt = lname(t[5]), lf = lname(t[7]);
	std::string b;
	if (op == "==")
		b = beq(lt);
	else if (op == "!=")
		b = bne(lt);
	else if (op == "<")
		b = blt(lt);
	else if (op == "<=")
		b = ble(lt);
	else if (op == ">")
		b = bgt(lt);
	else if (op == ">=")
		b = bge(lt);
	else
		throw Error("[boolop]: ERROR: unknown relop \"" + op + "\"");

	return atom("t0", t[1]) + "\n" + atom("t1", t[3]) + "\n" + b + "\n\tj " + lf;
}

std::string ASM_generator::beq(const std::string s)
{ return "\tbeq t0, t1, " + s; }

std::string ASM_generator::bne(const std::string s)
{ return "\tbne t0, t1, " + s; }

std::string ASM_generator::bgt(const std::string s)
{ return "\tbgt t0, t1, " + s; }

std::string ASM_generator::bge(const std::string s)
{ return "\tbge t0, t1, " + s; }

std::string ASM_generator::bgtz(const std::string s)
{ return "\tbgtz t0, " + s; }

std::string ASM_generator::blt(const std::string s)
{ return "\tblt t0, t1, " + s; }

std::string ASM_generator::ble(const std::string s)
{ return "\tble t0, t1, " + s; }

std::string ASM_generator::bltz(const std::string s)
{ return "\tbltz t0, " + s; }

std::string ASM_generator::slt(const std::string s)
{ return "\tslt " + s + ", t0, t1"; }

//==================================================================
//                 ARITHMETIC
//==================================================================

//tN -> -(8 + 4N)(s0), the temps slot below the saved ra and s0
std::string ASM_generator::offset(const std::string t)
{
	//throw if form is not "t[numerals]"
	if (t.size() < 2 || t[0] != 't'
		|| t.find_first_not_of("0123456789", 1) != std::string::npos)
		throw Error("[offset]: ERROR: not a temp \"" + t + "\"");
	const unsigned long n = 8 + 4 * std::stoul(t.substr(1));
	//lw/sw offsets are 12-bit signed, -2048 is the lowest reachable slot
	if (n > 2048)
		throw Error("[offset]: ERROR: " + t + " is past the 12-bit offset range");
	return "-" + std::to_string(n) + "(s0)";
}

//temp -> lw from offset
//literal -> li
std::string ASM_generator::atom(const std::string reg, const std::string s)
{
	if (s[0] == 't')
		return lw(reg + ", " + offset(s));
	return li(reg + ", " + s);
}

std::string ASM_generator::assign(const std::string s)
{
	const std::vector< std::string > t = split(s);
	return atom("t0", t[2]) + "\n" + sw("t0, " + offset(t[0]));
}

std::string ASM_generator::neg(const std::string s)
{
	const std::vector< std::string > t = split(s);
	if (t[2] != "-")
		throw Error("[neg]: ERROR: unknown unary operator \"" + t[2] + "\"");
	return atom("t0", t[3]) + "\n\tneg t0, t0\n" + sw("t0, " + offset(t[0]));
}

//t1 := t2 op t3
//loads lhs into t0 + rhs into t1, result into t0, stored to t1s slot
std::string ASM_generator::binop(const std::string s)
{
	const std::vector< std::string > t = split(s);
	const std::string & op = t[3];
	std::string r;
	if (op == "+")
		r = add("t0");
	else if (op == "-")
		r = sub("t0");
	else if (op == "*")
		r = mul("t0");
	else if (op == "/")
		r = div("t0");
	else if (op == "%")
		r = rem("t0");
	else
		throw Error("[binop]: ERROR: unknown operator \"" + op + "\"");

	return atom("t0", t[2]) + "\n" + atom("t1", t[4]) + "\n" + r + "\n"
		+ sw("t0, " + offset(t[0]));
}

std::string ASM_generator::add(const std::string s)
{ return "\tadd " + s + ", t0, t1"; }

std::string ASM_generator::sub(const std::string s)
{ return "\tsub " + s + ", t0, t1"; }

std::string ASM_generator::mul(const std::string s)
{ return "\tmul " + s + ", t0, t1"; }

std::string ASM_generator::div(const std::string s)
{ return "\tdiv " + s + ", t0, t1"; }

std::string ASM_generator::rem(const std::string s)
{ return "\trem " + s + ", t0, t1"; }

std::string ASM_generator::addi(const std::string s)
{ return "\taddi " + s; }

std::string ASM_generator::li(const std::string s)
{ return "\tli " + s; }

std::string ASM_generator::lw(const std::string s)
{ return "\tlw " + s; }

std::string ASM_generator::sw(const std::string s)
{ return "\tsw " + s; }


void ASM_generator::read_file(const std::string file)
{
	std::ifstream f(file);
	
    if (!f.is_open())
	{
		Error e({"[read_file]: FAILED TO OPEN FILE \"" + file + "\""});
		std::cerr << e.message << std::endl;
		throw e;
    }

    std::stringstream buffer;
    buffer << f.rdbuf();
    f.close();
		std::string line = "";
	for (const auto & k : buffer.str())
	{
		line += k;
		if (k == '\n' || line == "END")
		{
			if (line != "")
				file_content.push_back(line);
			line = "";
		}
	}
}
