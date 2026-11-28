# a base-class method that only raises, overridden by one answering an Integer
# (prime's PseudoPrimeGenerator shape): the call's slot holds the nil the raising
# version joins, and the known-class call of the override is lifted into it.
# The plain Integer was assigned to the nil-holding slot and the C did not build.
class Base
  def initialize(ubound = nil) = @ubound = ubound
  def succ
    raise NotImplementedError, "need to define `succ'"
  end
  def each
    if @ubound
      loop do
        prime = succ
        break if prime > @ubound
        yield prime
      end
    else
      loop { yield succ }
    end
  end
end
class Gen < Base
  def initialize
    @n = 1
    super
  end
  def succ = @n += 1
end
r = []
Gen.new.each { |x| r << x; break if x >= 5 }
p r
