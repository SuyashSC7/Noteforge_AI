# 2.1 **compiler versus interpreter vs hybrid 2.pdf**

## Overview
- **Compiler**  
  Translates *entire* source code into machine code **before** execution.  
  Produces an executable file.

- **Interpreter**  
  Translates and executes the program *statement by statement* at runtime.

- **Hybrid Implementation System**  
  Combines the two: first compiles to **bytecode**, then a **Virtual Machine (VM)** interprets or JIT‑compiles that bytecode into native machine code.

## Compiler
- **Process**  
  ```
  Source Code → Compiler → Machine Code (Executable) → OS Executes
  ```
- **Key Features**  
  - Fast execution due to pre‑compiled binaries.  
  - Enables aggressive **code optimization**.  
  - Detects **compile‑time errors** before any execution.  
- **Advantages**  
  - Fast runtime performance.  
  - Early error detection.  
- **Disadvantages**  
  - Longer build time.  
  - Larger binaries.

## Interpreter
- **Process**  
  ```
  Source Code → Interpreter → Execute Each Line Immediately
  ```
- **Key Features**  
  - No separate compilation step.  
  - Errors reported *at runtime*, often during the execution of the problematic line.  
- **Advantages**  
  - Easy debugging.  
  - No compilation time.  
- **Disadvantages**  
  - Slower execution (overhead per statement).  
  - Requires translation on every run.

## Hybrid Implementation System
- **Process**  
  ```
  Source Code → Compiler → Bytecode (.class, .pyc, .js)  
  Bytecode → Virtual Machine (interprets or JIT‑compiles) → Machine Code → Execution
  ```
- **Key Features**  
  - **Bytecode** is a portable intermediate representation.  
  - **VM** (e.g., JVM, CLR, Python VM) handles platform‑specific translation.  
  - Often employs **Just‑In‑Time (JIT) compilation** for speed.  
- **Advantages**  
  - *Write Once, Run Anywhere* (platform independence).  
  - Faster than pure interpretation.  
- **Disadvantages**  
  - Requires a VM at runtime.  
  - Slight startup overhead compared to native binaries.

## Comparison Table

| Feature | **Compiler** | **Interpreter** | **Hybrid** |
|---------|--------------|-----------------|------------|
| **Translation** | Entire program at once | One statement at a time | Compile to bytecode → interpret/JIT |
| **Execution** | After compilation | During interpretation | VM executes bytecode |
| **Speed** | Fastest | Slowest | Usually slower than full compiler but faster than interpreter |
| **Error detection** | Compile‑time, all errors | One error at a time during execution | Compile‑time + run‑time |
| **Examples** | C, C++, Go, Rust | Python, Ruby | Java, C#, Kotlin |

## Memory Tip  
- **Compiler** = Compile everything first.  
- **Interpreter** = Interpret line by line.  
- **Hybrid** = Compile to bytecode + VM execution.

## Simple Analogy
```
English Book Translation
──────────────────────
Compiler : Translate entire book → read translated book.
Interpreter : Translate sentence by sentence while reading.
Hybrid : Translate to a universal language (bytecode) → local translator (VM) converts as you read.
```

## Likely Exam Questions
1. **Define** the main differences between a compiler, interpreter, and a hybrid implementation system.  
2. **Explain** why hybrid systems are described as “Write Once, Run Anywhere.”  
3. **List** advantages and disadvantages of each implementation approach.  
4. **Illustrate** the translation and execution flow for a Java program compiled with `javac` and run on the JVM.  
5. **Discuss** the role of the Virtual Machine in hybrid implementation systems.

---

# 2.2 **steps compiler.pdf**

## Compilation Process
Transforming high‑level code into target machine code proceeds through six phases.

```
Source Program
   ↓ 1. Lexical Analysis
   ↓ 2. Syntax Analysis
   ↓ 3. Semantic Analysis
   ↓ 4. Intermediate Code Generation
   ↓ 5. Code Optimization
   ↓ 6. Code Generation → Target Code
```

---

### 1. Lexical Analysis (Scanner)
- Reads characters → groups into **tokens**.  
- Example tokenization:
  ```
  a = b + 5;
  ```
  | Token | Symbol | Description |
  |-------|--------|-------------|
  | Identifier | a | variable name |
  | Assignment | = | operator |
  | Identifier | b | variable name |
  | Operator | + | addition |
  | Constant | 5 | numeric literal |
  | Separator | ; | statement terminator |

### 2. Syntax Analysis (Parser)
- Receives tokens, checks against language grammar.  
- Builds a **parse tree**.  
- Reports syntax errors if structure violates grammar.

### 3. Semantic Analysis
- Ensures **meaningful** program: type checking, scope resolution, function‑argument validity.  
- Example:
  ```
  int a;
  a = "Hello";   // **Type error**
  ```

### 4. Intermediate Code Generation
- Generates an **intermediate representation (IR)** easier to optimize and target‑agnostic.  
- Example conversion:
  ```
  a = b + 5;
  ```
  →  
  ```
  t1 = b + 5
  a = t1
  ```

### 5. Code Optimization
- Removes redundant or unnecessary instructions.  
- Example:
  ```
  Before: x = 10 * 5;
  After : x = 50;
  ```
- Goal: faster runtime, smaller binary, lower memory usage.

### 6. Code Generation
- Translates IR into **target assembly** or **machine code**.  
- Example mapping:
  ```
  t1 = b + 5
  ```
  →  
  ```
  MOV AX, b
  ADD AX, 5
  MOV a, AX
  ```

---

## Quick Revision – Key Questions per Phase

| Phase | Question |
|-------|----------|
| Lexical Analysis | What are **tokens**? |
| Syntax Analysis | Is the program **grammatically correct**? |
| Semantic Analysis | Does the program **make sense** semantically? |
| Intermediate Code | How can we **internally represent** the program? |
| Optimization | Can we **make it faster** or smaller? |
| Code Generation | How do we produce the **target code**? |

---

## Likely Exam Questions
1. **List** the six phases of compilation and give a brief description of each.  
2. **Explain** how a semantic error differs from a syntax error, providing an example.  
3. **Illustrate** the transformation from source code `a = b + 5;` to intermediate code and then to assembly.  
4. **Discuss** the purpose of the intermediate representation in the compilation pipeline.  
5. **Describe** an example optimization that a compiler might perform during the optimization phase.

---

# 1.4 **Language_Design_Influence_2.pdf**

## How Large Programs Influenced Object‑Oriented Language Design

### 1. The Large Bank Program Example
| Category | Data | Operations |
|----------|------|------------|
| **Customer** | Name, Address | `deposit()`, `withdraw()`, `changeAddress()` |
| **Account** | Number, Balance | `deposit()`, `withdraw()`, `transfer()` |
| **Transaction** | Amount, Date | `record()` |
| **Loan** | Interest, Principal | `repay()`, `calculateInterest()` |

- **Scale**: Thousands of customers, accounts