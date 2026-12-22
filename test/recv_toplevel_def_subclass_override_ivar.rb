# The receiver is an ivar read through a reader declared to answer Base:
# the subclass's own method answers, an Integer joined with the
# top-level def's Integer.
def total = 1
public :total
class Base; end
class A < Base; def total = 10; end
class B < A; def total = super + 5; end
class Holder
  # @rbs @m: Base

  def initialize(m) = @m = m
  #: () -> Base
  def m = @m
end
s = 0
[Holder.new(Base.new), Holder.new(A.new), Holder.new(B.new)].each { |h| s += h.m.total * 2 }
p s
