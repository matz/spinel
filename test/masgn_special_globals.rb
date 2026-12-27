# A multiple assignment to a global the runtime keeps: $/, $stdout, $stderr, $_, $~
old, $/ = $/, "x"
p old, $/
$/ = old
$_, b = "line", 3; p $_, b
o = $stdout
require "stringio"
s = StringIO.new
x, $stdout = $stdout, s
puts "captured"
$stdout = x
p s.string
$stdout, y = o, 2
p y
($stderr, z), w = [$stdout, 5], 6
p z, w
$stderr = STDERR
def m
  before, $/ = $/, "|"
  r = "a|b|".each_line.to_a + ["c|".chomp]
  r
ensure
  $/ = before
end
p m, $/
begin
  a, $/ = 1, 2
rescue TypeError => e
  p e.message, a
end
v = (q, $/ = "z", "y")
p v, q, $/
$/ = "\n"
"abc" =~ /b/
k, $~ = $~, nil
p k[0], $~
# (the targets are written left to right, a nested group in its turn)
a = b = nil
begin
  $0, (a, b) = 1, [2, 3]
rescue TypeError => e
  p e.message, a, b
end
old, (a, *b), $, = $,, [1, 2, 3], nil
p old, a, b
@v = 0
$/, ((a, @v), b) = "\n", [[4, 5], 6]
p a, @v, b
r = ($/, (a, b) = "\n", 7)
p r, a, b
