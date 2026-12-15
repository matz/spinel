# An alias of a Kernel function in a class, beside a method of the same name elsewhere
class Foo
  alias fpp puts
  def m = fpp("in foo")
end
Foo.new.m
class Sub < Foo
  def n = fpp("in sub")
end
Sub.new.n
begin
  Foo.new.fpp("x")
rescue NoMethodError => e
  puts e.message
end
p Foo.new.respond_to?(:fpp), Foo.new.respond_to?(:fpp, true)
alias say puts
class Bar
  def say(x) = puts("Bar#say #{x}")
  def go = say("hi")
end
say "top"
Bar.new.go
def outer = say("outer")
outer
p respond_to?(:say, true), respond_to?(:say)
alias pp2 puts
p respond_to?(:pp2, true)
pp2 "x"
module Say
  alias shout puts
  def hello = shout("hello from Say")
end
class Host
  include Say
  def go = shout("host")
end
Host.new.hello
Host.new.go
p Host.new.respond_to?(:shout, true)

class Base
  alias fmt format
  def show(n) = fmt("%03d", n)
end
class Child < Base
  def fmt(*a) = "child fmt"
  def run = [show(7), fmt("%d", 1)]
end
class Other < Base
  def run = [show(8), self.fmt("%x", 255), send(:fmt, "%o", 8)]
end
p Child.new.run
p Other.new.run

alias tell puts
class Mute
  def tell(*) = :muted
  def go = tell("no")
end
p Mute.new.go
class Loud
  def go = tell("yes")
end
Loud.new.go
module Quiet
  def tell(*) = :quiet
end
class Q
  include Quiet
  def go = tell("q")
end
p Q.new.go
p respond_to?(:tell, true), respond_to?(:tell)
class GBase
  alias gfmt format
  def show(n) = gfmt("%03d", n)
end
class GChild < GBase
  def gfmt(*a) = "child gfmt"
end
p GBase.new.show(7)
p GChild.new.show(7)

class Selfy
  alias_method :out, :print
  def go = self.out("selfy\n")
end
Selfy.new.go

module Tools
  alias tp p
  def show(x) = tp(x)
end
class UsesTools
  include Tools
end
UsesTools.new.show(5)

class Bo < BasicObject
  def go = ::Kernel.puts("bo")
end
Bo.new.go

class Lp
  alias forever loop
  def go
    i = 0
    forever { i += 1; break if i > 2 }
    i
  end
end
p Lp.new.go
