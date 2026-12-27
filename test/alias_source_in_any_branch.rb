# An alias takes the method its name has where the alias runs, whichever def or
# attr_* call of a rescue, a case, a loop or a branch made it, not a later def
# of the name nor a subclass's.
class Parent
  def add(x) = "parent#{x}"
  begin; rescue StandardError; def add(a0) = 1..3; end
  alias push add
end
class Doc < Parent
  def add(x) = "doc#{x}"
end
p Doc.new.push(1)
class Acc
  (ARGV.empty? ? (attr_accessor :n) : nil)
  alias get_n n
  def n = -1
end
p Acc.new.get_n
class Mod
  attr_accessor :n if ARGV.empty?
  alias n2 n
  alias n2= n=
  def n = -1
  def n=(v)
    @n = v * 10
  end
end
m = Mod.new
m.n2 = 4
p m.n2, m.n
m.n = 4
p m.n2
class Raised
  def add(x) = "raised#{x}"
  begin; Integer("z"); rescue ArgumentError; def add(x) = "rescued#{x}"; end
  alias push add
  def add(x) = "late#{x}"
end
p Raised.new.push(1), Raised.new.add(1)
p Raised.instance_method(:push).original_name
class Loop
  def add(x) = "loop#{x}"
  while ARGV.size > 5; def add(x) = "in#{x}"; break; end
  alias push add
end
class LoopKid < Loop
  def add(x) = "kid#{x}"
end
p LoopKid.new.push(1), LoopKid.new.add(1)
class Arm
  def who = __method__
  case ARGV.size when 0 then def who = [__method__, 1] end
  alias w2 who
  def who = 0
end
p Arm.new.w2, Arm.new.who
class Sect
  private
  def hi = 1
  case ARGV.size when 4 then def hi = 2 end
  alias yo hi
  public
  def hi = 3
  def go = yo
end
p Sect.new.go
p((Sect.new.yo rescue "private"))
module Mix
  def hi = 1
  begin; raise "x"; rescue; def hi = 2; end
  alias yo hi
  def hi = 3
end
class User; include Mix; end
p User.new.yo, User.new.hi
Built = Class.new do
  def hi = 1
  case ARGV.size when 4 then def hi = 2 end
  alias yo hi
  def hi = 3
end
p Built.new.yo
begin
  class Never
    attr_reader :n if ARGV.size > 3
    alias get_n n
    def n = -1
  end
rescue NameError => e
  puts e.message
end
def go(x) = "a#{x}"
case ARGV.size when 9 then def go(x) = 2 end
alias go2 go
def go(x) = 3
p go2(1), go(1)

# a module prepended under a condition answers ahead of the class's own method
module Ahead; def m = :ahead; end
class Under
  prepend Ahead if ARGV.empty?
  begin
    def m = :own
  rescue
    def m = :other
  end
  def m = :own_again
  alias saved m
end
p Under.new.saved, Under.new.m
