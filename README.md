# kainshell

A small Unix shell written from scratch in C, with nothing but POSIX system calls. I built it to understand what really happens between typing a command and seeing its output.

```text
/home/kain > printf "b\na\nb\n" | sort | uniq > names.txt
/home/kain > cat < names.txt
a
b
```

## What it can do

- Run any program on the `PATH`, with arguments and quotes
- Read from and write to files: `<`, `>`, `>>`
- Pipes, up to 16 commands in one line
- `cd` and `exit`, which have to run inside the shell itself
- Ctrl+C stops the running program and not the shell, Ctrl+D leaves
- Passes on exit codes, and runs scripts: `kainshell < script.txt`

## How a line runs

1. `split_words` cuts the line into words. Quotes keep spaces together, and `<`, `>` and `|` become words of their own.
2. `parse` sorts the words into commands, one for each part between two pipes.
3. `cd` and `exit` change the shell, so they run directly. A child process could only change itself.
4. Everything else gets its own child with `fork`. The child connects its input and output with `dup2` and then becomes the program with `execvp`.
5. The shell closes its copies of the pipes and waits for every child. If it kept the write end open, the reader would wait forever.

## Build and test

Linux, macOS or WSL:

```bash
cmake -B build && cmake --build build
./build/kainshell
./test.sh
```

## Not there yet

Variables, `*`, background jobs with `&`, history and tab completion.
