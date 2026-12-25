# spinel: int64
# An ivar an RBS seed declares Integer, written a value whose kind only the
# run time knows (`v` is a String in a call that never runs): it may be an
# Integer past the machine word, which is an Integer as declared, so the
# slot holds it as CRuby does.
def id(v) = v
id("s") if ARGV.size > 99

class Acc
  # @rbs @t: Integer
  # @rbs @u: Integer?

  attr_accessor :t, :u

  def initialize(v)
    @t = id(v)
    @u = id(nil)
  end

  def bump
    @t += 1
    @u ||= id(3)
    self
  end

  def pick = @u = [10**30, "x"][0]
end

a = Acc.new(5).bump
p a.t, a.u, a.pick, a.u + 1
b = Acc.new(10**30).bump
p b.t, b.u
b.t = id(2**70)
p b.t
b.t = id(7)
p b.t * 2

class Kid < Acc
  def more = @t + 1
end
p Kid.new(2**64).more
