# The value of a `then` block that calls, on a boxed StringScanner or
# StringIO, a name a builtin class answers too: the block's value was typed as
# the builtin's answer, and the C did not compile.
require "strscan"
require "stringio"

s = [StringScanner.new("test me"), 1].first
p s.then { |x| x.scan(/te/) }
p s.then { |x| [x.size, 1] }
v = s.then { |x| x.size if x }
p v
p s.yield_self { |x| x.scan(/zz/) }
p s.then { |x| x.then { |y| y.scan(/st/) } }

io = [StringIO.new("a\nb\n"), 1].first
p io.then { |x| x.size }
p io.then { |x| x.lines rescue x.read }

n = ["abab", 1].first
p n.then { |x| x.scan(/ab/) }
p n.then { |x| x.size }
