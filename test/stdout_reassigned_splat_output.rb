# A bare puts or print with a splat in a program that assigns $stdout writes
# through $stdout as the other forms do: it was refused ("unsupported print
# while the program reassigns $stdout"), as Tempfile's forwarders are when a
# lowering leaves them bare (`def print(*objects) = @tmpfile.print(*objects)`).
require "stringio"

parts = ["a", "b"]
old = $stdout
$stdout = StringIO.new
print(*parts)
puts(*parts)
puts(*[])
out = $stdout.string
# The splat is evaluated before $stdout is read, as for the bare call.
other = StringIO.new
puts(*($stdout = other; ["c"]))
$stdout = old
p out
p other.string
