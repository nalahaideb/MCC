#include <iostream>
#include "lexer.cpp"
#include "parser.cpp"
#include "symtable.cpp"
#include "IR_translator.cpp"
#include "IR_interpreter.cpp"
#include "asm_generator.cpp"

//true if s ends with x
static bool ends(const std::string & s, const std::string & x)
{
	return s.size() >= x.size() && s.compare(s.size() - x.size(), x.size(), x) == 0;
}

//prints what went wrong + the accepted commands
static int usage(const std::string & msg)
{
	std::cerr << "mcc: error: " << msg << "\n"
			  << "usage: ./mcc --tokens file.mc\n"
			  << "       ./mcc --ast    file.mc\n"
			  << "       ./mcc --check  file.mc\n"
			  << "       ./mcc --ir     file.mc\n"
			  << "       ./mcc file.mc -o file.s\n";
	return 1;
}

//switch case is huge, need to package cases into functions after finishing assembly generator
int main(int argc, char * argv[])
{
	//if flag == tokens -> lexer
	//if flag == ast    -> lexer -> parser
	//if flag == check  -> lexer -> parser -> typer, etc...
	bool errors = false;
	std::string flag = "";
	std::string file = "";
	std::string asm_out = "";

	//switched manually for checking specific error types
	bool debug_prints = false;

	//position in flags is the mode
	//no flag is RISC output
	const std::vector< std::string > flags = {"", "--tokens", "--ast", "--check", "--ir"};
	auto known = [&](const std::string & f)
	{
		return std::find(flags.begin() + 1, flags.end(), f) != flags.end();
	};

	if (argc < 2)
		return usage("no input file given");
	for (int i = 1; i < argc; ++i)
	{
		const std::string a = argv[i];
		if (a == "-o")
		{
			if (i + 1 >= argc || !ends(argv[i + 1], ".s"))
				return usage("-o needs an output file ending in .s");
			asm_out = argv[++i];
		}
		else if (a.rfind("--", 0) == 0)
		{
			if (!known(a))
				return usage("unknown flag \"" + a + "\"");
			if (!flag.empty())
				return usage("only one flag allowed (\"" + flag + "\" and \"" + a + "\")");
			flag = a;
		}
		else if (a.rfind("-", 0) == 0)
		{
			if (known("-" + a))
				return usage("unknown flag \"" + a + "\", did you mean \"-" + a + "\"?");
			return usage("unknown flag \"" + a + "\"");
		}
		else if (ends(a, ".mc"))
		{
			if (!file.empty())
				return usage("only one input file allowed (\"" + file + "\" and \"" + a + "\")");
			file = a;
		}
		else if (ends(a, ".s"))
			return usage("output file \"" + a + "\" must follow -o");
		else
			return usage("expected a .mc input file, got \"" + a + "\"");
	}
	if (file.empty())
		return usage("no input .mc file given");
	if (!flag.empty() && !asm_out.empty())
		return usage("-o is only used when compiling to RISC-V (no flag)");
	if (!std::ifstream(file).is_open())
		return usage("cannot open \"" + file + "\"");

	const int mode = std::find(flags.begin(), flags.end(), flag) - flags.begin();
	try
	{
		switch (mode)
		{
		case 1: //tokens
			{
				Lexer lexer;
				lexer.read_file(file);
				std::vector< std::pair< std::string, token > > r = lexer.lex();
				lexer.to_file();
				break;
			}
		case 2: //ast
			{
				Lexer lexer;
				lexer.read_file(file);
				std::vector< std::pair< std::string, token > > r = lexer.lex();
				grammar * g = new grammar;
				std::vector< token > list;
				for (const auto & t : r)
					list.push_back(t.second);
				Parser p(list, g);
				delete g;
			    p.print_tree();
				
				break;
			}
		case 3: //type checker
			{
				Lexer lexer;
				lexer.read_file(file);
				std::vector< std::pair< std::string, token > > r = lexer.lex();
				grammar * g = new grammar;
				std::vector< token > list;
				for (const auto & t : r)
					list.push_back(t.second);
				Parser p(list, g);
				delete g;
				Symtable symtable;
				
				symtable.check_program(p.get_root());
				std::cout << "OK";
				break;
			}
		case 4: //IR
			{
				Lexer lexer;
				lexer.read_file(file);
				std::vector< std::pair< std::string, token > > r = lexer.lex();
				grammar * g = new grammar;
				std::vector< token > list;
				for (const auto & t : r)
					list.push_back(t.second);
				Parser p(list, g);
				delete g;

				Symtable symtable;
				symtable.check_program(p.get_root());

				IR_translator ir_trans;
				ir_trans.translate(p.get_root());
				std::string ir_file = ir_trans.to_file(file);
				IR_interpreter ir_interp;
				ir_interp.read(ir_file);
				ir_interp.evaluate();
				ir_interp.to_file(ir_file);
				
				break;
			}
		case 0: //RISC output
			{
				Lexer lexer;
				lexer.read_file(file);
				std::vector< std::pair< std::string, token > > r = lexer.lex();
				grammar * g = new grammar;
				std::vector< token > list;
				for (const auto & t : r)
					list.push_back(t.second);
				Parser p(list, g);
				delete g;

				Symtable symtable;
				symtable.check_program(p.get_root());

				IR_translator ir_trans;
				ir_trans.translate(p.get_root());
				std::string ir_file = ir_trans.to_file(file);

				ASM_generator asm_;
				asm_.read_file(ir_file);
				asm_.run();
				asm_.to_file(asm_out.empty() ? file : asm_out);

				break;
			}
		}
	}
	catch (Error & e)
	{
		//part 1 requires output to file, part 2 and on require std::cerr output
		if (mode == 1)
		{
			std::ofstream f(file.substr(0, file.size() - 3) + ".err");
			f << e.message << std::endl;
		}
		else
		{
			//standard error messages are just "error: line x:" so this
			//converts my other error types to that
			if (debug_prints)
			{
				std::cout << e.message << std::endl;
			}
			else
			{
				unsigned int start = e.message.find("ERROR");
				unsigned int end = e.message.rfind(':');
				std::string s;
				for (unsigned int i = start; i <= end; ++i)
					if (ISALPHA(e.message[i]))
						s += std::tolower(e.message[i]);
					else
						s += e.message[i];
				std::cerr << s << std::endl;
			}
		}
		errors = true;
	}
	
	//needs to return 1 on error 
	return errors;
}
