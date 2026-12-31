# A method Enumerable or Comparable gives comes ahead of a top-level def of its name, which is Object's and private.
class Bag
  include Enumerable
  def each = (yield 4; yield 5; self)
end

class Level
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(other) = n <=> other.n
  def inspect = "L#{n}"
end

class Mine
  def count(a) = [:mine, a]
  def first(*a) = [:mine, a]
  def clamp(a, b) = [:mine, a, b]
end

class Plain; end

class Gone < Bag
  undef_method :count
end

def count(x) = [:top, x]
def first(*x) = [:top, x]
def clamp(x, lo, hi) = [:top, x]

def try
  p yield
rescue NoMethodError => e
  puts e.message
end

[Bag.new, Mine.new, [4, 4], Plain.new, Gone.new].each { |t| try { t.count(4) } }
[Bag.new, Mine.new, [4, 5]].each { |t| try { t.first }; try { t.first(1) } }
[Level.new(5), Mine.new, Plain.new].each { |t| try { t.clamp(Level.new(1), Level.new(3)) } }
p count(1), first(1, 2), clamp(1, 2, 3)
