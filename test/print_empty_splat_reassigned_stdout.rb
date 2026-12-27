# print of an empty splat prints $_, and a splat is evaluated before $stdout is read, while the program reassigns $stdout
require 'stringio'

def last_line
  $_ = "LAST"
  print(*[])
end
def last_line2(a)
  $_ = "L2"
  print(*a, *a)
end
def last_line3(a) = [1].each { print(*a) }
def cap
  old = $stdout
  $stdout = io = StringIO.new
  yield
  io.string
ensure
  $stdout = old
end
p cap { last_line }
p cap { last_line2([]) }
p cap { last_line2([1]) }
p cap { last_line3([]) }
p cap { last_line3(["x", nil, :y]) }
p cap { p(print(*[1])) }
p cap { p(puts(*[1])) }
# the arguments are evaluated before $stdout is read
a = StringIO.new
b = StringIO.new
old = $stdout
$stdout = a
puts(*[($stdout = b; "x")], 1)
$stdout = a
print(*[($stdout = b; "y")], k: 1)
$stdout = old
p a.string, b.string
class Lines
  attr_reader :l
  def initialize = @l = []
  def write(*s) = (@l << s; 1)
end
o = Lines.new
$stdout = o
print(*%w[a b])
puts(*%w[c d])
$stdout = old
p o.l.flatten.join
