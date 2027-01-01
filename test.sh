#!/bin/sh
# Runs lines through kainshell and compares with what should come out.  Use: ./test.sh path/to/kainshell
sh=$(realpath "${1:-./build/kainshell}"); dir=$(mktemp -d); cd "$dir" || exit 1; bad=0
check() { got=$(printf "$2\n" | "$sh" 2>&1); if [ "$got" = "$3" ]; then echo "ok    $1"; else echo "WRONG $1: got '$got', wanted '$3'"; bad=1; fi; }
code() { printf "$2\n" | "$sh" >/dev/null 2>&1; got=$?; if [ $got = "$3" ]; then echo "ok    $1"; else echo "WRONG $1: exit code $got, wanted $3"; bad=1; fi; }
check "runs a program"            'echo hello'                          'hello'
check "empty lines do nothing"    '\n   \necho x'                       'x'
check "quotes keep spaces"        'echo "a  b" '"'c | d'"               'a  b c | d'
check "writes and reads a file"   'echo one > f\ncat < f'               'one'
check "adds to a file"            'echo one > g\necho two >> g\ncat g'  "one
two"
check "works without spaces"      'echo hi>h\ncat<h'                    'hi'
check "one pipe"                  'echo b > p\necho a >> p\nsort p | head -n 1' 'a'
check "three pipes"               'echo b > q\necho a >> q\necho b >> q\ncat q | sort | uniq | grep -c .' '2'
check "cd moves the shell"        'cd /\npwd'                           '/'
check "a quoted > is text"        'echo ">"'                            '>'
check "unknown command"           'nope123'                             'kainshell: nope123: command not found'
check "missing file"              'cat < nofile'                        'kainshell: nofile: No such file or directory'
check "missing quote"             'echo "a'                             'kainshell: missing closing quote'
check "pipe to nothing"           'ls |'                                'kainshell: nothing on one side of |'
code  "exit with a number"        'exit 7'                              7
code  "unknown command is 127"    'nope123'                             127
code  "ends by itself at the end" 'true'                                0
rm -rf "$dir"; exit $bad
