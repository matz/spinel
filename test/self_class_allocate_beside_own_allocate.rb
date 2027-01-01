# `self.class.allocate` in a program where another class has an `allocate` of
# its own: the object is of the receiver's class, and a subclass's own
# `allocate` answers for that subclass.
class Pool
  def self.allocate = super
  attr_accessor :k
end

class Day
  def initialize(n) = @n = n
  def set(n) = @n = n
  attr_reader :n

  def copy
    obj = self.class.allocate
    obj.set(@n)
    obj
  end

  def blank = self.class.allocate
end

class DayTime < Day
  def at = [@n, @at]
end

class Alone
  def initialize = @v = 1
  attr_accessor :v
  def twin
    o = self.class.allocate
    o.v = @v + 1
    o
  end
end

def show(x) = [x.copy.class, x.copy.n, x.blank.n]
p show(Day.new(1)), show(DayTime.new(2)), DayTime.new(3).copy.at
p Alone.new.twin.v, Pool.allocate.k

class Base
  attr_accessor :v
  def fresh
    o = self.class.allocate
    o.v ||= 0
    o
  end
end

class Counted < Base
  @made = 0
  class << self
    attr_reader :made
    def allocate
      @made += 1
      o = super
      o.v = 10
      o
    end
  end
end

class Plain < Base; end

[Base.new, Counted.new, Plain.new].each { |x| p [x.fresh.class, x.fresh.v] }
p Counted.made
