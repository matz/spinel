# spinel: int64
# An ivar declared Integer is written a value whose kind only the run time knows. The one Bignum is made in to_s, which an interpolation calls
# with no call of its name.
def id(v) = v
id("s") if ARGV.size > 99

class Acc
  # @rbs @t: Integer

  attr_accessor :t
  def initialize(v) = @t = id(v)
end

class Wide
  attr_reader :w
  def to_s
    @w = id(18446744073709551616)
    "wide"
  end
end
o = Wide.new
puts "a #{o}"
v = o.w
a = Acc.new(v)
p a.t, a.t + 1
