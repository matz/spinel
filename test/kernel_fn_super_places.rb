# ...ahead of and behind the def, in a subclass, a module, a class method.
class A
  def go(x) = puts(x)
end
A.new.go 1
class A
  def puts(*a) = super("own", *a)
end
A.new.go 2
class B < A
end
B.new.go 3
class C1
  puts "body"
  def self.puts(*a) = super("cls", *a)
  puts "body2"
end
class E
  def exit(*a) = super(*a)
  def q
    exit 4
  rescue SystemExit => e
    [e.status, e.message]
  end
  def putc(x) = super
  def go = putc("z")
  def rand(*) = super
  def r = [rand(1), rand(1..1), rand.class]
  def srand(x) = super
  def s = [srand(3), srand(4)][1]
end
p E.new.q
E.new.go
puts
p E.new.r, E.new.s
A.new.send(:puts, 7)
A.new.method(:puts).call(8)

# modules, and a class between that has the name too
module Loud
  def puts(*a) = super("loud", *a)
  def format(*a) = "[" + super + "]"
end
class Cc
  include Loud
  def go = puts(1)
  def f = format("%d", 2)
end
Cc.new.go
$stdout.puts Cc.new.f
class Dc
  prepend Loud
  def puts(*a) = super("Dc", *a)
  def go = puts(1)
end
Dc.new.go
class Ec
  def puts(*a) = super("Ec", *a)
  def go = puts(1)
end
class Fc < Ec
end
class Gc < Fc
  def puts(*a) = super("Gc", *a)
end
class Hc < Gc
  def puts(*a)
    super
    super()
    super(*a)
  end
end
Fc.new.go
Gc.new.go
Hc.new.go
module Midt
  def puts(*a) = super("mid", *a)
end
class At
  include Midt
  def puts(*a) = super("own", *a)
  def go(x) = puts(x)
end
class Bt < At
  prepend Midt
end
At.new.go 4
Bt.new.go 5
