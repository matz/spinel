# A class method written in `class << self` whose bare `allocate` or `new`
# builds the class it is called on, reached for a subclass through super or
# through the arm of a version entry, builds the subclass

class Day
  def initialize(year) = @year = year
  attr_reader :year

  class << self
    def civil(year = -4712)
      o = allocate
      o.send(:initialize, year)
      o
    end
    alias_method :new, :civil
  end
end

class Stamp < Day
end

def make(klass, a) = klass.new(a)

s = make(Stamp, 2001)
p [s.class, s.year]

class Stamp
  def self.new(*args) = super
end

s = make(Stamp, 2002)
p [s.class, s.year]
p [Stamp.new(3).class, Stamp.civil(4).class, Day.new(5).class, make(Day, 6).class]

class Box
  def initialize(v) = @v = v
  attr_reader :v

  class << self
    def build(v) = new(v)

    def raw(v)
      o = allocate
      o.send(:initialize, v)
      o
    end
  end
end

class Crate < Box
  def self.build(v) = super(v * 10)
  def self.raw(v) = super
end

class Bin < Crate
end

p [Box.build(1).class, Crate.build(1).class, Crate.build(1).v, Bin.build(1).class]
p [Box.raw(2).class, Crate.raw(2).class, Bin.raw(2).class, Bin.raw(2).v]
