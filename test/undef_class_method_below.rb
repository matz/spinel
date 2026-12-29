# A class method calls, on self, a class method that a class below undefines
class Base
  attr_reader :v
  def initialize(v) = @v = v
  def self.word(a = 0, b: 1) = [a, b, block_given?]
  def self.bare = word
  def self.dotted = self.word(1, b: 2)
  def self.block(*r) = word(*r) { 1 }
  def self.make = new(3).v
end
class Mid < Base; end
class Low < Mid; end
class Closed < Base
  class << self
    undef_method :word, :new
  end
end
class Again < Closed
  def self.word(*) = :again
end

def t
  p yield
rescue NameError => e
  puts e.class, e.message
end

def all
  [Base, Mid, Low, Closed, Again].each do |k|
    t { k.bare }
    t { k.dotted }
    t { k.block(7) }
    t { k.make }
  end
end

t { Closed.bare }
t { Closed.make }
all
class Mid
  class << self
    undef word
  end
end
t { Mid.bare }
t { Base.bare }
all
class Low
  def self.word(*) = :low
end
all
class Mid
  def self.word(*) = :mid
end
t { Mid.bare }
all
