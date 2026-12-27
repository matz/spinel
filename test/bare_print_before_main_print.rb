# A print with no argument prints $_ until main has a print of its own, and
# $stdout.print does after it too.
$_ = "line\n"
print
def self.print = puts("main")
print
$stdout.print
