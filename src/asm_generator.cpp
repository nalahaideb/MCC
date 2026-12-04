#include "asm_generator.h"
#include "error.h"
#include "helper.h"
#include <sstream>
#include <fstream>
#include <algorithm>

//picks the handler for one IR line based off its first token, same layout
//as IR_interpreter::decide then lowers IR code into RISC-V 
std::vector< std::string > ASM_generator::lower(const std::string s)
{
	std::vector< std::string > out;

	const std::vector< std::string > t = split(s);
	//read_file stores "END" and its trailing '\n' as separate lines,
	//so the "\n" after every function splits to nothing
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
	else //RETURN
		out.push_back(ret(s));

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
	if (t[2] == "CALL") //functions
	{
		const std::string f = t[3].substr(0, t[3].find('('));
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
	return binop(s); //binary operator
}

//t1 := CALL read()
void ASM_generator::read(const std::string s)
{
	const std::string dest = split(s)[0];
	output.push_back("\tli a7, 5");
	output.push_back("\tecall");
	output.push_back("\tsw a0, " + offset(dest));
}

//t2 := CALL print(t1)
void ASM_generator::print(const std::string s)
{
	output.push_back(atom("a0", args(s)[0]));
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

//l1 -> l1_(func name)
//fname holds the current funcs orignal name
std::string ASM_generator::lname(const std::string l)
{
	return l + "_" + fname;
}

//LABEL l1 -> l1_fact:
std::string ASM_generator::label(const std::string s)
{
	return lname(split(s)[1]) + ":";
}

//GOTO l1 -> j l1_fact
std::string ASM_generator::jump(const std::string s)
{
	return "\tj " + lname(split(s)[1]);
}

//IF t1 relop t2 THEN l1 ELSE l2
//loads lhs into t0 + rhs into t1, branches on the relop to a local label
//that jumps to the THEN label, falls through to a jump to the ELSE label
//branches only reach 4KiB, j reaches 1MiB, long enough THEN bodies branch to a jump
//  b<op> t0, t1, if<line>_f
//  j     l2_f
//if<line>_f:
//  j     l1_f
std::string ASM_generator::boolop(const std::string s)
{
	const std::vector< std::string > t = split(s);
	const std::string & op = t[2];
	//IF t1 relop t2 THEN l1 ELSE l2 -> branch on relop, j to else label
	const std::string lt = lname("if" + std::to_string(position));
	const std::string lf = lname(t[7]);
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
	else //>=
		b = bge(lt);
	return atom("t0", t[1]) + "\n" + atom("t1", t[3]) + "\n" + b + "\n\tj " + lf
		+ "\n" + lt + ":\n\tj " + lname(t[5]);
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
	else //%
		r = rem("t0");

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

std::string ASM_generator::mv(const std::string s)
{ return "\tmv " + s; }

std::string ASM_generator::jal(const std::string s)
{ return "\tjal " + s; }

//==================================================================
//                 FUNCTIONS
//==================================================================

//"FUNCTION f(t1, t2)" / "t1 := CALL f(t2, t3)" -> {t2, t3}
std::vector< std::string > ASM_generator::args(const std::string s)
{
	const size_t open = s.find('('), close = s.rfind(')');
	std::string inner = s.substr(open + 1, close - open - 1);
	for (char & c : inner)
		if (c == ',')
			c = ' ';
	return split(inner);
}

//highest temp N from the FUNCTION line at i through its END,
//8 bytes for ra + s0, 4 per temp, rounded up to 16
unsigned int ASM_generator::frame(const size_t i)
{
	unsigned long n = 0;
	for (size_t j = i; j < file_content.size(); ++j)
	{
		std::string line = file_content[j];
		if (j > i && split(line)[0] == "END")
			break;
		//temps inside calls/headers come after the '(', "fact(t8)" -> "t8",
		//the name before it is skipped so a function named t600 isnt a temp
		for (std::string w : split(line))
		{
			if (w.find('(') != std::string::npos)
				w = w.substr(w.find('(') + 1);
			while (!w.empty() && (w.back() == ')' || w.back() == ','))
				w.pop_back();
			if (w.size() > 1 && w[0] == 't'
				&& w.find_first_not_of("0123456789", 1) == std::string::npos)
				n = std::max(n, std::stoul(w.substr(1)));
		}
	}
	return (8 + 4 * n + 15) / 16 * 16;
}

//FUNCTION f(t1, t2)
//saves ra + caller s0 under sp, s0 = entry sp,
//reserves the frame, params stored in a0-a7
std::string ASM_generator::func(const std::string s)
{
	const std::vector< std::string > t = split(s);
	fname = t[1].substr(0, t[1].find('('));
	const unsigned int fsize = frame(position);
	const std::vector< std::string > p = args(s);

	std::string r = "\nfn_" + fname + ":\n"
		+ sw("ra, -4(sp)") + "\n"
		+ sw("s0, -8(sp)") + "\n"
		+ mv("s0, sp") + "\n"
		+ addi("sp, sp, -" + std::to_string(fsize));
	for (size_t k = 0; k < p.size(); ++k)
		r += "\n" + sw("a" + std::to_string(k) + ", " + offset(p[k]));
	return r;
}

//END -> ret_f:, frame is dropped through s0
std::string ASM_generator::end(const std::string)
{
	return "ret_" + fname + ":\n"
		+ mv("sp, s0") + "\n"
		+ lw("ra, -4(sp)") + "\n"
		+ lw("s0, -8(sp)") + "\n"
		+ "\tret";
}

//RETURN t1 -> value into a0, jump to the epilogue
std::string ASM_generator::ret(const std::string s)
{
	return atom("a0", split(s)[1]) + "\n\tj ret_" + fname;
}

//t1 := CALL f(t2, t3)
//args into a0-a7, jal, a0 into the dest slot
std::string ASM_generator::call(const std::string s)
{
	const std::vector< std::string > t = split(s);
	const std::string name = t[3].substr(0, t[3].find('('));
	const std::vector< std::string > a = args(s);

	std::string r;
	for (size_t k = 0; k < a.size(); ++k)
		r += atom("a" + std::to_string(k), a[k]) + "\n";
	return r + jal("fn_" + name) + "\n" + sw("a0, " + offset(t[0]));
}

//==================================================================
//                 DRIVER + FILE I/O
//==================================================================

//add .text then establish stub jump fn to enter main 
void ASM_generator::enter()
{
	output.push_back("\t.text");
	output.push_back(jal("fn_main"));
}

//RARS exit after main returns
void ASM_generator::exit()
{
	output.push_back(li("a7, 10"));
	output.push_back("\tecall");
}

//emits the entry stub, then lowers file_content line by line,
//position = current line for frame()
void ASM_generator::run()
{
	enter();
	exit();
	for (position = 0; position < file_content.size(); ++position)
	{
		const std::vector< std::string > v = lower(file_content[position]);
		output.insert(output.end(), v.begin(), v.end());
	}
}

void ASM_generator::to_file(const std::string f)
{
	const bool is_s = f.size() > 2 && f.compare(f.size() - 2, 2, ".s") == 0;
	const std::string path = is_s ? f : stem(f) + ".s";
	std::ofstream out(path);
	if (!out.is_open())
		throw Error("[ASM_generator::to_file]: ERROR: FAILED TO OPEN FILE \""
					+ path + "\"");
	for (const auto & l : output)
		out << l << '\n';
}


void ASM_generator::read_file(const std::string file)
{
	std::ifstream f(file);
	
    if (!f.is_open())
	{
		Error e({"[ASM_generator::read_file]: FAILED TO OPEN FILE \"" + file + "\""});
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
