# `obj.__send__(:initialize, ...)` as a statement, where the initialize ends in
# an Integer or nil and a subclass nothing builds has one ending in nil: the
# call is of a C function that returns nothing, and did not compile.
class Day
  attr_reader :jd, :day
  def initialize(jd, day = nil)
    @jd = jd
    @day = day
  end
  def self.make(jd, day = nil)
    obj = allocate
    obj.__send__(:initialize, jd, day)
    obj
  end
end
class Hour < Day
  def initialize(jd, day = nil)
    super
    @hour = 1
    nil
  end
end
p Day.make(3, 5).day
p Day.make(3).day
p Day.make(7).jd
