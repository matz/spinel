# spinel: int64
# An ivar declared Integer is written a value whose kind only the run time knows. Only a method nothing names makes a Bignum, so
# the word slot stands; the program still answers as CRuby does.
def id(v) = v
id("s") if ARGV.size > 99

class Acc
  # @rbs @t: Integer

  attr_accessor :t
  def initialize(v) = @t = id(v)
end

class Wide
  def limit=(n)
    @limit = n + 18446744073709551616
  end

  def limit = @limit
end

a = Acc.new(5)
a.t += 1
p a.t, Wide.new.limit
a.t = id(-3)
p a.t * 2
