# MCC

A MiniC to RISC-V compiler written in C++.

MCC takes a `.mc` source file through five stages, each one building on the last:

| # | Stage | What it does |
|---|-------|--------------|
| 1 | Lexer | splits the source into tokens on whitespace and recognized strings/characters |
| 2 | Parser | arranges the tokens into an AST using the LL(1) grammar rules in `src/grammar.h` |
| 3 | Type checker | deduces and checks the types of declared variables and assignments from the AST |
| 4 | IR code | lowers the AST into IR code (assumes the earlier stages found no errors) |
| 5 | RISC-V assembly | lowers the IR code further into RISC-V assembly |

The full grammar and the LL(1) argument are in [`docs/grammar.md`](docs/grammar.md).

## Dependencies

**Required**

- A C++17 compiler (`g++` or `clang++`)
- `make`

**Optional**

- [RARS](https://github.com/TheThirdOne/rars), the RISC-V assembler and runtime simulator, to run the generated `.s` files
- Java (8 or newer), which RARS needs

MCC uses only the C++ standard library, so there is nothing else to install.

## Setup

```sh
git clone https://github.com/nalahaideb/MCC MCC
cd MCC
make
```

This builds the `mcc` executable in the project root. Run `make clean` to remove it.

## Usage

Each flag stops the compiler after the given stage. Only one flag is allowed per run.

| Stage | Command | Output |
|-------|---------|--------|
| Lexer | `./mcc --tokens file.mc` | token list written to `file.out` (errors to `file.err`) |
| Parser | `./mcc --ast file.mc` | AST printed to stdout |
| Type checker | `./mcc --check file.mc` | `OK` printed to stdout |
| IR code | `./mcc --ir file.mc` | IR written to `file.ir`, then interpreted with its output in `file.out` |
| RISC-V | `./mcc file.mc -o file.s` | assembly written to `file.s` (`-o` is optional) |

From stage 2 on, errors are printed to stderr as `error: line x:` and `mcc` exits with status 1.

### Running the assembly

With RARS installed, the generated assembly can be run from the command line:

```sh
./mcc file.mc -o file.s
java -jar rars.jar nc file.s
```

`nc` hides the RARS copyright notice so only the program's output is printed.

## How it works

The sections below follow this small program through each stage:

```c
int add(int a, int b) {
    return a + b * 2;
}
int main() {
    print(add(1, 3));
    return 0;
}
```

### 1. Lexer (`src/lexer.cpp`)

A DFA-style scanner that reads the whole file into a buffer and consumes it one token at a time, always taking the longest match (`<=` over `<`, `==` over `=`).

- **Identifiers** follow the C convention: a letter or `_`, then letters, digits or `_`.
- **Keywords** (`int`, `bool`, `if`, `else`, `while`, `return`, `true`, `false`, `print`, `read`) are matched before identifiers, so they can't be used as names.
- **Integers** are 32-bit. A literal larger than 2147483647 is a lexical error.
- **Comments** (`//` and `/* */`) are stripped, and the line count is kept across block comments so later errors report the right line.
- **Output**: one `line TOKEN` pair per line in `file.out`, or the first lexical error in `file.err`.

### 2. Parser (`src/parser.cpp`)

A table-driven LL(1) parser generated from the grammar rules in `src/grammar.h`.

- The EBNF grammar is rewritten to remove left recursion and left-factored. Repetitions such as `{ "," Param }` become `...Chain` productions that can derive epsilon.
- On startup the parser computes the NULLABLE, FIRST and FOLLOW sets and builds a parse table from them. The sets are listed in `docs/grammar.md`.
- The one conflict, the dangling `else`, is settled by a priority rule: an `else` always joins the nearest `if`.
- Tokens are read left to right and build a concrete syntax tree, which is collapsed into an AST. `--ast` prints the AST as an S-expression:

  ```
  (program (fun int add (params (int a) (int b)) (block (return (+ a (* b 2)))))
           (fun int main (params) (block (print (call add 1 3)) (return 0))))
  ```

- A token the parse table has no entry for is a syntax error. The parser stops and reports the line instead of printing a partial tree.

### 3. Type checker (`src/symtable.cpp`)

Walks the AST with a symbol table: a linked list of hash tables, one per open scope.

- **First pass**: collects every function signature, so functions can call each other in any order, including mutual recursion.
- **Second pass**: opens a scope for each function and each `{ }` block, binds parameters and declarations into the current scope, and closes the scope when the block ends. Inner blocks may shadow outer variables, but not redeclare one in the same scope.
- **Checks**: identifiers are declared before use; assignment, argument and return types match; `if`/`while` conditions are `bool`; calls pass the right number of arguments (at most 8); and `main` exists with no parameters and the right return type.
- **Output**: `--check` prints `OK`.

### 4. IR translator and interpreter (`src/IR_translator.cpp`, `src/IR_interpreter.cpp`)

The translator lowers the checked AST into architecture-independent three-address code:

```
FUNCTION add(t1, t2)          FUNCTION main()
t4 := t1                      t2 := 1
t6 := t2                      t3 := 3
t7 := 2                       t1 := CALL add(t2, t3)
t5 := t6 * t7                 t4 := CALL print(t1)
t3 := t4 + t5                 t5 := 0
RETURN t3                     RETURN t5
END                           END
```

- Every instruction is a copy, a unary or binary operation on at most two operands, a `LABEL`, `GOTO`, `IF a relop b THEN l1 ELSE l2`, `CALL` or `RETURN`.
- Variables are mapped to temps (`t1`, `t2`, ...) through a stack of scopes like the type checker's. Temp and label numbering restarts in every function.
- `&&`, `||` and `!` become branches, so they short-circuit. Where a boolean is used as a value, it is stored as `0` or `1`.
- `print` and `read` are built-in `CALL`s.

The interpreter then runs the IR file as a check on the translation before any assembly is generated. It executes the IR top to bottom, follows `GOTO`/`IF` to labels, and keeps a stack of frames so calls and recursion each get their own temps. Its printed output goes to `file.out`.

### 5. RISC-V generator (`src/asm_generator.cpp`)

Lowers the IR one line at a time into RV32 assembly for RARS.

- **Entry stub**: the program starts with `jal fn_main`, then an `exit` ecall once `main` returns.
- **Frames**: each function saves `ra` and the caller's `s0`, sets `s0` as its frame pointer, and reserves `8 + 4N` bytes (rounded up to 16) where `N` is the highest temp number in the function. Temp `tN` lives at `-(8 + 4N)(s0)`.
- **Instructions**: each IR line loads its operands into `t0`/`t1` (`lw` for temps, `li` for literals), does the operation, and stores the result back to the destination temp's slot.
- **Calls**: arguments go in `a0`-`a7`, the callee stores them to its parameter slots, and the return value comes back in `a0`. `RETURN` jumps to a shared `ret_<function>` epilogue.
- **Labels**: IR labels are suffixed with the function name (`l1` in `main` becomes `l1_main`) because IR label numbers restart in every function.
- **Branches**: `IF` becomes a conditional branch to a local label that jumps to the `THEN` label, followed by a `j` to the `ELSE` label. This keeps long `THEN` bodies inside the 4 KiB range of a conditional branch.
- **Built-ins**: `print` uses ecall 1 and then ecall 11 for a newline. `read` uses ecall 5.

## Limitations

**Language**

- The only types are `int` and `bool`. There are no arrays, pointers, strings, floats or global variables (yet). A program is a list of functions.
- Every declaration needs an initializer (`int x = 0;`, not `int x;`).
- Comparisons don't chain: `a < b < c` and `a == b == c` are syntax errors.
- Functions take at most 8 parameters, matching the 8 argument registers `a0`-`a7`. Stack-passed arguments aren't supported.
- Compilation stops at the first error. There is no error recovery.

**Code generation**

- **No register allocation.** Every temp has a stack slot, and every IR instruction loads from and stores back to memory. `add` above becomes 26 instructions, 18 of them in the body. Most of those are `lw`/`sw` pairs.
- **No IR optimization.** Every variable read is copied into a fresh temp first (`t4 := t1`), constants get their own temp (`t7 := 2`), and temps are never reused.
- **Frames are sized by the highest temp number**, not the number of temps in use at once. Unused results such as `t4 := CALL print(t1)` still get a slot.
- **Frame size limit.** `lw`/`sw` offsets are 12-bit signed, so a function that numbers past about 510 temps fails with an error instead of compiling.
- **Every `IF` costs two jumps**, even when the `THEN` label is the next line, which is the usual case.
- Small redundancies remain, such as `j ret_add` directly before `ret_add:`, and saving `ra` in leaf functions that never call anything.

**Tooling**

- Stages pass data through files: the IR is written to disk, then read back by both the interpreter and the generator.
- `--tokens` writes next to the input file, but `.ir`, `.out` (from `--ir`) and `.s` (without `-o`) are written to the current directory.

## Proposed optimizations

Roughly in the order they would be built, since each one depends on the ones before it:

1. **IR cleanup.** Copy propagation and constant folding would remove most `t4 := t1` and `t7 := 2` lines. RISC-V's immediate forms (`addi`, `slti`, `andi`) could then take a literal operand directly instead of loading it with `li`.
2. **Control-flow graph.** Split each function into basic blocks at `LABEL`, `GOTO` and `IF`, with edges for each jump and fall-through.
3. **Liveness analysis.** A backwards dataflow pass over the CFG that computes, for each instruction, which temps are still needed afterwards. On its own this enables dead-code elimination (dropping stores whose result is never read) and smaller frames (slots can be reused once a temp is dead).
4. **Register allocation by graph coloring.** Build an interference graph from the liveness results, with an edge between two temps that are live at the same time. Then color it with the free registers: `t2`-`t6` and `s1`-`s11`, about 16 in all, after reserving `t0`/`t1` for scratch and `s0` for the frame pointer.
   - **Optimistic coloring (Briggs):** Chaitin's allocator spills a node as soon as it can't prove the node will get a color. The optimistic version pushes it on the stack anyway and only spills if no color is actually free when it is popped, which gives fewer spills.
   - **Coalescing:** merge the two temps in a copy like `t4 := t1` into one when that can't make coloring fail (the Briggs or George test). The copy then disappears.
   - **Calling convention:** temps live across a `CALL` go in callee-saved `s` registers, which the prologue saves and the epilogue restores. Short-lived temps go in caller-saved `t` registers.
   - With this, `add` above becomes `li t0, 2` / `mul t0, a1, t0` / `add a0, a0, t0` / `ret`: 4 instructions instead of 26.
5. **Branch and peephole cleanup.** When the `THEN` label directly follows the `IF`, emit one inverted branch to the `ELSE` label and fall through, and keep the long-range form only for bodies that need it. Then remove jumps to the next line, `sw`/`lw` pairs of the same slot, and `ra` saves in leaf functions.
