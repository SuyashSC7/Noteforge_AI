# NoteForge AI

NoteForge AI is a command-line tool that turns a folder of study material into
structured study notes, multiple-choice quizzes and exam question papers. It
reads PDF, DOCX, PPTX, TXT and Markdown files, and uses the Groq API for the AI
part. Output is generated only from the files you provide.

## Requirements

- A C++17 compiler (clang++ or g++)
- Libraries: [cpr](https://github.com/libcpr/cpr) and
  [nlohmann/json](https://github.com/nlohmann/json)
- `pdftotext` (from poppler) for PDF extraction
- Python 3 with `python-docx` and `python-pptx` for DOCX and PPTX extraction
- A Groq API key

## Setup

1. Set your API key as an environment variable. It is never stored in the code
   or in Git:
   ```
   export groq_api="your-key-here"
   ```
2. Edit `PYTHON` and `SCRIPT` at the top of `main.cpp` so they point to your
   Python interpreter and to `extract.py` (see Known limitations).

## Build

```
clang++ -std=c++17 main.cpp -I/opt/homebrew/include -L/opt/homebrew/lib -lcpr -o notforge
```

## Usage

```
./notforge <folder>
```

Then type one of these at the `:` prompt:

| Input | What it does |
|---|---|
| `notes` | Generates study notes into `output/notes.md` |
| `quiz` | Generates and runs a 10-question multiple-choice quiz |
| `paper` | Generates a 30-mark exam paper into `output/paper.md` |
| `clear` | Resets the conversation |
| `c` | Quits |
| anything else | Asks a question about your files |

## How it works

**Extraction.** Each file is converted to plain text: `pdftotext` for PDFs, and
a Python script for DOCX and PPTX.

**Small folders.** If the estimated size of the whole folder fits the token
budget, every file is sent to the model with each request.

**Large folders.** Models have a limited context window, and the API also has a
tokens-per-minute limit, so a large folder cannot be sent at once. In that case:

1. **Chunking.** Each document is split into chunks of about 8000 characters
   with 800 characters of overlap, so an idea cut at a boundary appears whole in
   at least one chunk. The cut point is chosen from a priority list: page break,
   slide marker, blank line, line break, sentence end, space, and finally a hard
   cut that never splits a UTF-8 character.
2. **Summaries.** Each chunk is summarized once by the model. The summaries are
   used only to help find relevant chunks, and the original text is always kept.
3. **Cache.** Summaries and notes are saved in `cache/`, keyed by a fingerprint
   of the chunk text. Each chunk is processed only once, unchanged chunks are
   skipped on later runs, and an interrupted run resumes where it stopped.
   Changing the chunk size invalidates the cache.
4. **Chat.** Each question is matched against the chunks by keywords. A chunk
   scores 3 points per keyword in its filename, 2 in its summary and 1 in its
   text. Only the best chunks that fit the token limit are sent with the
   question. If nothing matches, the model is told so, and it must say the files
   do not cover the question instead of answering from general knowledge.
5. **Notes.** Notes are generated from the original chunks, one request per chunk, and
   then joined in order by the program. Summaries are not used here, because
   summarizing loses formulas and exact definitions.
6. **Quiz and paper.** The model is given a sample of chunks spread evenly
   across every file, and is told it is seeing only a sample.

**Rate limits.** Requests that hit a rate limit are retried, waiting as long as
the server asks (the `retry-after` header), with a limited number of attempts.

**Output formats.** Notes and papers are returned as Markdown text. The quiz is
returned as JSON, which is parsed and validated, and invalid questions are
skipped.

## Known limitations

- The Python and script paths in `main.cpp` are hard-coded.
- Token counts are estimated as characters divided by 4, which can be off by up
  to 2x for dense text.
- On a low Groq tier (8000 tokens per minute), the first run on a large folder
  is slow. Later runs use the cache.
- For large folders, `quiz` and `paper` see only a sample of the material.
- DOCX tables are extracted after the paragraphs, and PPTX speaker notes are not
  extracted.
- Only the top level of the folder is scanned, not subfolders.
- Old `.doc` and `.ppt` files are not supported.
- Generated content can contain mistakes. Check important details against the
  source files.

## Project layout

```
main.cpp      main program
prompts.h     all prompt text
extract.py    DOCX and PPTX text extraction
cache/        saved summaries and notes (not committed)
output/       generated notes and papers (not committed)
```