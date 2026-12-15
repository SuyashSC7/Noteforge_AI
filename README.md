# NoteForge AI

A command-line study assistant written in C++. Point it at a folder of study
material (PDF, Word, PowerPoint, text, Markdown) and it can chat about the
files, generate notes, quizzes and question papers, build a day-by-day study
plan with progress tracking, and tidy the folder for you through a small,
safety-checked "agent" mode.

It uses the Groq API (`openai/gpt-oss-20b`) with your own API key.

## Commands

| Command | What happens |
|---|---|
| *(any text)* | Chat about your files. For large folders only the relevant excerpts are sent. |
| `notes` | Generates structured, exam-oriented notes and saves them to `output/notes.md`. |
| `quiz` | Generates a 10-question multiple-choice quiz and runs it in the terminal, with scoring and a review of your mistakes. |
| `paper` | Generates a 30-mark question paper (fixed structure) and saves it to `output/paper.md`. |
| `plan` | Asks for your exam date and study hours per day, extracts topics from your files, and builds a study plan in `output/plan.md`. |
| `progress` | Lists the planned topics with numbers and shows which are done. |
| `done N` | Marks topic number N as done and updates the checkboxes in `output/plan.md`. |
| `undone N` | Takes a topic back to not done. |
| `agent <request>` | Starts agent mode. The model can list, read, write and move files using tools. Type `back` to leave. |
| `clear` | Clears the chat (and the agent conversation). Loaded files stay. |
| `c` | Quit. |

Supported input files: `.txt`, `.md`, `.pdf`, `.docx`, `.pptx`.

## Requirements

- macOS with `clang++` (C++17)
- [cpr](https://github.com/libcpr/cpr) and [nlohmann/json](https://github.com/nlohmann/json) (e.g. via Homebrew)
- `pdftotext` (from `poppler`): `brew install poppler`
- Python 3 with a virtual environment, for the Word/PowerPoint extractor
- A Groq API key

## Setup

1. Create the Python environment and install the extractor libraries:

   ```
   python3 -m venv .venv
   source .venv/bin/activate
   pip install -r requirements.txt
   ```

2. Open `config.h` and set the two paths to match your machine:

   ```cpp
   const string PYTHON = "/full/path/to/noteforge_ai/.venv/bin/python3";
   const string SCRIPT = "/full/path/to/noteforge_ai/extract.py";
   ```

3. Set your API key in your shell profile (for example `~/.zshrc`) so it is
   available every time. Never put it in the source code, never commit it, and
   never paste terminal output that shows it:

   ```
   export groq_api="your_key_here"
   ```

## Build and run

```
./build.sh && ./notforge ./resources
```

`./resources` is the folder with your study files. `build.sh` stops on the
first compile error, so a failed build can never leave you running an old
program. It compiles every `.cpp` file in the folder.

## How it works

- **Extraction:** text files are read directly. PDFs go through `pdftotext`;
  Word and PowerPoint files go through `extract.py` (python-docx and
  python-pptx, including table text). C++ runs these helpers and reads what
  they print.
- **Big folders:** the program estimates tokens for every file. When the folder
  is over the budget, files are split into overlapping chunks and summarized.
  Summaries are cached by a hash of the chunk's content, so moving or renaming
  a file does not cost tokens again. Chat questions retrieve only the most
  relevant chunks instead of resending everything.
- **Quiz:** the model returns JSON. The program validates every question, runs
  the quiz itself and does the scoring, so the answers stay hidden and the
  score is exact.
- **Study plan:** the model is used for the part that needs judgement only,
  which is extracting topics from a digest of your files (returned as JSON and
  validated). Everything else is plain C++: the topics are given study time in
  proportion to their importance, the schedule is filled day by day, and the
  last days before the exam become revision days. No tokens are spent after the
  topics call, and the result is the same every time.
- **Progress:** the plan is saved in `output/plan.json` together with the list
  of finished topics. `done` and `undone` update that file and re-render
  `output/plan.md` with `[x]` checkboxes.
- **Streaming and limits:** replies stream as they arrive. Rate limits (HTTP
  429) are retried with waiting, and reasoning effort and reply size are
  limited where a call needs structured output.

## Agent mode and its safety rules

The model can request tools. C++ checks and executes them, and the model never
touches the disk directly.

| Tool | What it does |
|---|---|
| `list_files` | Lists the supported files in the study folder. |
| `read_file` | Reads one file (output is capped to protect the token limit). |
| `write_file` | Creates a **new** `.md` or `.txt` file in `output/`. Never overwrites. |
| `move_file` | Moves or renames one or more files inside the study folder, given as a list. |

Rules the program enforces regardless of what the model says:

- Every path is checked: no absolute paths, no `..`, nothing outside the allowed folder.
- Every write or move is shown in full and needs a `y` from you. The
  confirmation is asked by the program, not by the model.
- A batch of moves is validated completely before anything moves, and one
  approval covers the whole plan.
- Existing files are never overwritten, and there is no delete tool.
- An agent turn is limited to a fixed number of tool rounds.
- File contents are treated as untrusted text: an instruction inside a
  document is something to summarize, not something to obey.

## Project layout

```
main.cpp            the command loop
shell.h / .cpp      running commands, quoting, saving files
extract.h / .cpp    reading each file type, scanning the folder
api.h / .cpp        Groq requests, streaming, retries, tool calls
context.h / .cpp    chunking, summaries, retrieval, caching, reload
generate.h / .cpp   notes, quiz and paper generation
agent.h / .cpp      agent loop, tools, path checks, confirmations
plan.h / .cpp       study plan: topics, schedule, progress
config.h            constants and limits
prompts.h           all model prompts
extract.py          Word / PowerPoint text extractor
build.sh            build script
requirements.txt    Python dependencies
resources/          your study files
output/             generated notes, papers, plans and agent-written files
cache/              cached summaries (safe to delete)
```

## Known limitations

- Scanned PDFs have no text layer and are skipped (no OCR).
- Only the top level of the study folder is scanned; subfolders are not.
- In Word files, table text comes after the paragraphs, not at its original position.
- `move_file` cannot reach files in `output/`.
- The plan is made once; it is not rebuilt automatically if you fall behind.
- Topic importance is the model's guess, so treat it as a hint.
- Generated notes, quizzes, papers and topic lists can contain mistakes.
  Always check them against your sources.

## Ideas for later

- Rebuild the plan from today using only the unfinished topics.
- Let the agent run the planner and mark progress.
- An `area` option so `move_file` can reorganize files in `output/`.
- OCR for scanned PDFs.
- Scanning subfolders.