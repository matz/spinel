# Kernel#p gives an object stored in $stdout the text and the newline as two
# arguments of its write, or in two calls when its write takes exactly one.
class Rest
  def initialize = @l = []
  attr_reader :l
  def write(*a) = (@l << a; 1)
end
class One < Rest
  def write(s) = (@l << s; 1)
end
class Opt < Rest
  def write(s, t = :none) = (@l << [s, t]; 1)
end
class Two < Rest
  def write(s, t) = (@l << [s, t]; 1)
end
class Three < Rest
  def write(s, t, u) = (@l << [s, t, u]; 1)
end
class Inherits < Opt
end

class Shown
  def initialize(s) = @s = s
  def inspect = @s
end

def cap(o)
  old = $stdout
  $stdout = o
  begin
    r = yield
  rescue ArgumentError => e
    r = e.message
  ensure
    $stdout = old
  end
  puts "#{o.class} #{o.l.inspect} #{r.inspect}"
end

[Rest, One, Opt, Two, Three, Inherits].each do |k|
  cap(k.new) { p 1 }
  cap(k.new) { p "a", nil }
  cap(k.new) { p [1, :b] }
  cap(k.new) { p }
  cap(k.new) { p k: 1 }
  cap(k.new) { p Shown.new("two\nlines\n") }
  cap(k.new) { p Shown.new("") }
end

# each argument's inspect runs just before it is written
class Loud
  def initialize(n, l) = (@n = n; @l = l)
  def inspect = (@l << "inspect #{@n}"; "loud#{@n}")
end
o = Rest.new
cap(o) { p Loud.new(1, o.l), Loud.new(2, o.l); nil }

# an inspect that changes $stdout: the text goes to the new one
class Swap
  def initialize(o) = @o = o
  def inspect = ($stdout = @o; "swapped")
end
a = Rest.new
b = Rest.new
cap(a) { p Swap.new(b); nil }
puts b.l.inspect

# an IO and a StringIO take the line
require "stringio"
s = StringIO.new
$stdout = s
p 1, "x"
$stdout = STDOUT
p s.string
