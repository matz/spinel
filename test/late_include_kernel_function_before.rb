# A module that has a method of a Kernel function's name, included in a class
# reopened after a call: the call made before the include runs Kernel's.
$stderr = $stdout

module Tag
  def puts(*a) = super("tag", *a)
  def format(f, *a) = super("t" + f, *a)
  def raise(*a) = super(ArgumentError, "tag")
  def rand(*) = :tag
  def loop = :tag
  def catch(t) = :tag
  def exit(*) = :tag
end

# its own def of the name hands on by super
class Own
  def puts(*a) = super("own", *a)
  def format(f, *a) = super("o" + f, *a)
end
Own.new.puts(1)
p Own.new.format("%d", 1)
class Own
  include Tag
end
Own.new.puts(2)
p Own.new.format("%d", 2)

# a call with no receiver, or on self
class Bare
  def go = puts(1)
  def on_self = self.puts(2)
  def text = format("%02d", 3)
  def fails = raise("plain")
  def one = rand(1..1)
  def looped = loop { break 4 }
  def caught = catch(:x) { throw :x, 5 }
  def leave = exit(3)
end
def every(b)
  b.go
  b.on_self
  p b.text, b.one, b.looped, b.caught
  begin
    b.fails
  rescue => e
    p e
  end
  begin
    p b.leave
  rescue SystemExit => e
    p e.status
  end
  b.send(:puts, 6)
  b.method(:puts).call(7)
  b.instance_eval { puts(8) }
end
every(Bare.new)

# from outside, the function is private until the include has run
def outside(x)
  x.puts(9)
rescue NoMethodError => e
  p e.message
end
class Other
  def puts(x) = p([:other, x])
end
outside(Bare.new)
outside(Other.new)
begin
  Bare.new.puts(10)
rescue NoMethodError => e
  p e.message
end
begin
  Bare.new.public_send(:puts, 11)
rescue NoMethodError => e
  p e.message
end

class Bare
  include Tag
end
every(Bare.new)
outside(Bare.new)
Bare.new.puts(10)
Bare.new.public_send(:puts, 11)

# the super of a subclass whose parent takes the module later
class Parent
end
class Child < Parent
  def puts(*a) = super("child", *a)
end
Child.new.puts(1)
class Parent
  include Tag
end
Child.new.puts(2)

# a prepend, a Struct and an exception class
class Front
  def go = puts(1)
end
Front.new.go
class Front
  prepend Tag
end
Front.new.go

Rec = Struct.new(:a)
class Rec
  def go = puts(a)
end
Rec.new(1).go
class Rec
  include Tag
end
Rec.new(2).go

class Err < StandardError
  def go = puts(message)
end
Err.new("e").go
class Err
  include Tag
end
Err.new("f").go

# a parameter list Kernel's function does not take
module Odd
  def load = :odd
  def lambda(*a) = :odd
  def at_exit = :odd
  def catch(a, b = 1) = :odd
end
class Late
end
begin
  Late.new.load
rescue NoMethodError
  p :none
end
class Late
  include Odd
end
p Late.new.load, Late.new.lambda, Late.new.at_exit, Late.new.catch(1)
