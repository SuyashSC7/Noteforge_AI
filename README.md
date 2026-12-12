# NoteForge AI

A command-line study assistant written in C++. Point it at a folder of study
material (PDF, Word, PowerPoint, text, Markdown) and it can chat about the
files, generate notes, quizzes and question papers, and even tidy the folder
for you through a small, safety-checked "agent" mode.

It uses the Groq API (`openai/gpt-oss-20b`) and your own API key.

## What it can do

| Command | What happens |
|---|---|
| *(any text)* | Chat about your files. Only the relevant parts of large folders are sent. |
| `notes` | Generates structured, exam-oriented notes and saves them to `output/notes.md`. |
| `quiz` | Generates a 10-question multiple-choice quiz and runs it in the terminal with scoring and a review of your mistakes. |
| `paper` | Generates a 30-mark question paper (fixed structure) and saves it to `output/paper.md`. |
| `agent <request>` | Starts agent mode. The model can list, read, write and move files using tools. Type `back` to leave. |
| `clear` | Clears the chat (and the agent conversation). Loaded files stay. |
| `c` | Quit. |

Supported input files: `.txt`, `.md`, `.pdf`, `.docx`, `.pptx`.

## Requirements

- macOS with `clang++` (C++17)
- [cpr](https://github.com/libcpr/cpr) and [nlohmann/json](https://github.com/nlohmann/json) (e.g. via Homebrew)
- `pdftotext` (from `poppler`): `brew install poppler`
- Python 3 with a virtual environment for the Word/PowerPoint extractor
- A Groq API key

## Setup

1. Create the Python environment and install the extractor libraries:

   ```
   python3 -m venv .venv
   source .venv/bin/activate
   pip install -r requirements.txt
   ```

2. Open `main.cpp` and set the two constants near the top to the full paths on
   your machine:

   ```cpp
   const string PYTHON = "/full/path/to/noteforge_ai/.venv/bin/python3";
   const string SCRIPT = "/full/path/to/noteforge_ai/extract.py";
   ```

3. Set your API key in the terminal you run the program from. Never put it in
   the source code or commit it:

   ```
   export groq_api="your_key_here"
   ```

## Build and run

```
./build.sh && ./notforge ./resources
```

`./resources` is the folder containing your study files. `build.sh` stops on
the first compile error, so you never run an old build by mistake.

## How it works (short version)

- **Extraction:** text files are read directly. PDFs go through `pdftotext`;
  Word and PowerPoint files go through `extract.py` (python-docx and
  python-pptx, including table text). C++ runs these helpers and reads what
  they print.
- **Big folders:** the program estimates tokens for every file. When the
  folder is over the budget, files are split into overlapping chunks,
  summarized, and cached. Chat questions then retrieve only the most relevant
  parts instead of resending everything.
- **Quiz:** the model returns JSON. The program validates every question,
  runs the quiz itself, and does the scoring, so the answers stay hidden and
  the score is exact.
- **Streaming:** replies are streamed as they arrive.

## Agent mode and its safety rules

The model can request these tools. C++ checks and executes them. The model
never touches the disk directly.

| Tool | What it does |
|---|---|
| `list_files` | Lists the supported files in the study folder. |
| `read_file` | Reads one file (output is capped to protect the token limit). |
| `write_file` | Creates a **new** `.md` or `.txt` file in `output/`. Never overwrites. |
| `move_file` | Moves or renames files inside the study folder, given as a list. |

Rules the program enforces regardless of what the model says:

- Every path is checked: no absolute paths, no `..`, nothing outside the allowed folder.
- Every write or move is shown in full and needs a `y` from you. The
  confirmation is asked by the program, not by the model.
- A batch of moves is validated completely before anything moves; one approval covers the whole plan.
- Existing files are never overwritten, and there is no delete tool.
- Agent turns are limited to a fixed number of tool rounds.
- File contents are treated as untrusted text: an instruction inside a
  document is something to summarize, not something to obey.

## Project layout

```
main.cpp            the application
extract.py          Word / PowerPoint text extractor
build.sh            build script
requirements.txt    Python dependencies
resources/          your study files (not committed)
output/             generated notes, papers and agent-written files (not committed)
```

## Known limitations

- Scanned PDFs have no text layer and are skipped (no OCR yet).
- Only the top level of the study folder is scanned; subfolders are not.
- In Word files, table text is added after the paragraphs, not at its original position.
- `move_file` cannot reach files in `output/` yet.
- Generated notes, quizzes and papers can contain mistakes. Always check
  them against your sources.

## Roadmap

- Study plans: topics from your files, exam dates, and a day-by-day schedule with progress tracking.