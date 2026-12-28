# spinel: int64
# An ivar declared Integer is written a value whose kind only the run time knows. A Bignum is made in a writer only `+=` names.
def id(v) = v
id("s") if ARGV.size > 99

class Acc
  # @rbs @t: Integer

  attr_accessor :t
  def initialize(v) = @t = id(v)
end

class Wide
  attr_reader :limit
  def initialize = @limit = 1
  def limit=(n)
    @limit = n + 18446744073709551616
  end
end

w = Wide.new
w.limit += 1
a = Acc.new(w.limit)
p a.t, a.t + 1
