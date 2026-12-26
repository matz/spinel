# spinel: int64
# An ivar declared Integer is written a value whose kind only the run time knows. The one Bignum is made in a writer reached by a
# Method object of a run-time name, off a receiver only of a subclass.
def id(v) = v
id("s") if ARGV.size > 99

class Acc
  # @rbs @t: Integer

  attr_accessor :t
  def initialize(v) = @t = id(v)
end

class Base
  attr_reader :w
  def wide_0=(n)
    @w = n + 18446744073709551616
  end
end

class Sub < Base; end

s = Sub.new
s.method("wide_#{ARGV.size}=").call(1)
a = Acc.new(s.w)
p a.t, a.t + 1
