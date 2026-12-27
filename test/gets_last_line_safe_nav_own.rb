# the same beside a class with a gets of its own; a nil receiver evaluates no argument
require 'stringio'
class Src
  def gets(*) = "q"
  def readline(*) = "r"
end
def arg = (print "arg "; ",")
def a(io)
  $_ = "kept"
  r = io&.gets(arg)
  [r, $_]
end
def g(io)
  $_ = "kept"
  r = io&.gets
  [r, $_]
end
def r(io)
  $_ = "kept"
  l = io&.readline
  [l, $_]
end
p g(StringIO.new("a\n")), g(nil), g(StringIO.new(""))
p r(StringIO.new("a\n")), r(nil)
p g(Src.new), r(Src.new), a(nil), a(Src.new), a(StringIO.new("x,y"))
n = 0
srcs = [nil, Src.new, StringIO.new("z\n")]
$_ = "top"
srcs.size.times { (n += 1; srcs[n - 1])&.gets; p $_ }
p n
