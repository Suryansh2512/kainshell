/* kainshell: a small Unix shell.
 *
 * What happens to one line:
 *   read_line -> split into words -> split at "|" -> for each command: fork, set up files, exec
 * Commands that must change the shell itself (cd, exit) run without a fork.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_WORDS 256
#define MAX_COMMANDS 16

/* One command between two pipes, like: sort < names.txt > sorted.txt */
typedef struct {
    char *args[MAX_WORDS + 1]; /* ends with NULL, because execvp needs that */
    int argc;
    char *in;     /* file after <, or NULL */
    char *out;    /* file after > or >>, or NULL */
    int append;   /* 1 for >> */
} Command;

static int last_status = 0;

/* Cuts the line into words, in place. Quotes keep spaces together.
 * < > >> and | are words of their own, also without spaces around them.
 * Returns the number of words, or -1 if a quote is never closed. */
static int split_words(char *line, char **words, char *buffer) {
    int count = 0;
    char *p = line, *w = buffer;
    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        if (count == MAX_WORDS) {
            fprintf(stderr, "kainshell: too many words\n");
            return -1;
        }
        words[count++] = w;
        if (*p == '<' || *p == '>' || *p == '|') {
            *w++ = '\x01'; /* marks a real operator, so that echo ">" stays text */
            *w++ = *p;
            if (p[0] == '>' && p[1] == '>') { *w++ = '>'; p++; }
            p++;
            *w++ = '\0';
            continue;
        }
        while (*p && !strchr(" \t<>|", *p)) {
            if (*p == '"' || *p == '\'') {
                char quote = *p++;
                while (*p && *p != quote) *w++ = *p++;
                if (!*p) {
                    fprintf(stderr, "kainshell: missing closing quote\n");
                    return -1;
                }
                p++;
            } else {
                *w++ = *p++;
            }
        }
        *w++ = '\0';
    }
    return count;
}

/* Sorts the words into commands. Returns how many, or -1 for a line that makes no sense. */
static int parse(char **words, int count, Command *cmds) {
    int n = 0;
    memset(&cmds[0], 0, sizeof(Command));
    for (int i = 0; i < count; i++) {
        Command *c = &cmds[n];
        if (words[i][0] != '\x01') {
            c->args[c->argc++] = words[i];
            continue;
        }
        char *op = words[i] + 1;
        if (*op == '|') {
            if (c->argc == 0 || i + 1 == count) {
                fprintf(stderr, "kainshell: nothing on one side of |\n");
                return -1;
            }
            if (++n == MAX_COMMANDS) {
                fprintf(stderr, "kainshell: too many pipes\n");
                return -1;
            }
            memset(&cmds[n], 0, sizeof(Command));
            continue;
        }
        if (i + 1 == count || words[i + 1][0] == '\x01') {
            fprintf(stderr, "kainshell: no file after %s\n", op);
            return -1;
        }
        char *file = words[++i];
        if (*op == '<') c->in = file;
        else { c->out = file; c->append = op[1] == '>'; }
    }
    if (cmds[n].argc == 0) {
        fprintf(stderr, "kainshell: no command\n");
        return -1;
    }
    return n + 1;
}

/* Returns 1 if it was a builtin. */
static int run_builtin(Command *c) {
    if (strcmp(c->args[0], "exit") == 0) {
        exit(c->argc > 1 ? atoi(c->args[1]) : last_status);
    }
    if (strcmp(c->args[0], "cd") == 0) {
        const char *to = c->argc > 1 ? c->args[1] : getenv("HOME");
        last_status = 0;
        if (!to || chdir(to) != 0) {
            fprintf(stderr, "cd: %s: %s\n", to ? to : "HOME", to ? strerror(errno) : "not set");
            last_status = 1;
        }
        return 1;
    }
    return 0;
}

/* Connects a file to stdin or stdout. Only ever called in the child. */
static void redirect(const char *file, int flags, int to) {
    int fd = open(file, flags, 0644);
    if (fd < 0) {
        fprintf(stderr, "kainshell: %s: %s\n", file, strerror(errno));
        _exit(1);
    }
    dup2(fd, to);
    close(fd);
}

/* Runs all commands of a line at once. The output of each one is the input of the next. */
static void run(Command *cmds, int n) {
    pid_t pids[MAX_COMMANDS];
    int started = 0, before = -1; /* read end of the pipe from the command before */
    for (int i = 0; i < n; i++) {
        int fd[2] = {-1, -1};
        if (i + 1 < n && pipe(fd) != 0) { perror("pipe"); break; }
        fflush(stdout);
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            if (fd[0] >= 0) { close(fd[0]); close(fd[1]); }
            break;
        }
        if (pid == 0) {
            signal(SIGINT, SIG_DFL); /* Ctrl+C stops the program, not the shell */
            if (before >= 0) { dup2(before, STDIN_FILENO); close(before); }
            if (fd[1] >= 0) { dup2(fd[1], STDOUT_FILENO); close(fd[0]); close(fd[1]); }
            if (cmds[i].in) redirect(cmds[i].in, O_RDONLY, STDIN_FILENO);
            if (cmds[i].out) redirect(cmds[i].out, O_WRONLY | O_CREAT | (cmds[i].append ? O_APPEND : O_TRUNC), STDOUT_FILENO);
            execvp(cmds[i].args[0], cmds[i].args);
            fprintf(stderr, "kainshell: %s: %s\n", cmds[i].args[0], errno == ENOENT ? "command not found" : strerror(errno));
            _exit(errno == ENOENT ? 127 : 126);
        }
        /* The parent must close its copies, or the reader never sees the end of the input. */
        if (before >= 0) close(before);
        if (fd[1] >= 0) close(fd[1]);
        before = fd[0];
        pids[started++] = pid;
    }
    if (before >= 0) close(before);
    for (int i = 0; i < started; i++) {
        int status;
        while (waitpid(pids[i], &status, 0) < 0 && errno == EINTR) {}
        if (i == started - 1) last_status = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    }
}

int main(void) {
    char *line = NULL;
    size_t size = 0;
    int interactive = isatty(STDIN_FILENO);
    static Command cmds[MAX_COMMANDS];

    signal(SIGINT, SIG_IGN);
    while (1) {
        if (interactive) {
            char cwd[1024];
            printf("%s > ", getcwd(cwd, sizeof cwd) ? cwd : "kainshell");
            fflush(stdout);
        }
        ssize_t len = getline(&line, &size, stdin);
        if (len < 0) break; /* Ctrl+D, or the end of a script */
        line[strcspn(line, "\n")] = '\0';

        char *words[MAX_WORDS];
        char *buffer = malloc((size_t)len * 3 + 4); /* an operator needs up to 3 bytes: mark, sign, end */
        if (!buffer) { perror("malloc"); break; }
        int count = split_words(line, words, buffer);
        if (count < 0) last_status = 2;
        if (count > 0) {
            int n = parse(words, count, cmds);
            if (n < 0) last_status = 2;
            else if (n > 1 || !run_builtin(&cmds[0])) run(cmds, n);
        }
        free(buffer);
    }
    if (interactive) printf("\n");
    free(line);
    return last_status;
}
