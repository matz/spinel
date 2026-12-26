# spinel: int64
# An ivar declared Integer is written a value whose kind only the run time knows. A Bignum is made in writers named as the program
# runs, by a send and by a Method object, one inherited by the receiver's class, one mixed into it, and through an alias.
def id(v) = v
id("s") if ARGV.size > 99

class Acc
  # @rbs @t: Integer

  attr_accessor :t
  def initialize(v) = @t = id(v)
end

module Mixed
  def wide_m=(n)
    @w = n + 147573952589676412928
  end
end

class Wide
  include Mixed
  attr_reader :w
  def wide_a=(n)
    @w = n + 18446744073709551616
  end

  def wide_b=(n)
    @w = n + 36893488147419103232
  end

  def wide_c=(n)
    @w = n + 73786976294838206464
  end
  alias wide_d= wide_c=
end

class Sub < Wide; end

w = Sub.new
w.send("wide_#{["a", "b"][ARGV.size]}=", 1)
a = Acc.new(w.w)
p a.t, a.t + 1
w.method("wide_#{["b", "a"][ARGV.size]}=").call(2)
b = Acc.new(w.w)
p b.t, b.t - 1
w.method("wide_#{["m", "a"][ARGV.size]}=").call(3)
m = Acc.new(w.w)
p m.t
w.wide_d = 4
c = Acc.new(w.w)
p c.t
