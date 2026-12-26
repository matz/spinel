# spinel: int64
# An ivar declared Integer is written a value whose kind only the run time knows. A Bignum is made in methods named as the program
# runs, by a send and by a Method object, and through an alias.
def id(v) = v
id("s") if ARGV.size > 99

class Acc
  # @rbs @t: Integer
  attr_accessor :t
  def initialize(v) = @t = id(v)
end

class Wide
  def wide_a(n) = n + 18446744073709551616
  def wide_b(n) = n + 36893488147419103232
  def wide_c(n) = n + 73786976294838206464
  alias wide_d wide_c
end

w = Wide.new
last = ["a", "b"][ARGV.size]
a = Acc.new(w.send("wide_#{last}", 1))
p a.t, a.t + 1
b = Acc.new(w.method("wide_#{["b", "a"][ARGV.size]}").call(2))
p b.t, b.t - 1
c = Acc.new(w.wide_d(3))
p c.t
