# A held Method's call answers what a method_missing answers for the name
# it captures (alone, or beside another class's def of the name), and a
# composition `g >> h` of Methods answers h's value
class K
  def initialize(n) = (@n = n)
  attr_reader :n
end
class L
  def initialize(n) = (@n = n)
  def n = [@n]
end
class A
  def mk(x) = L.new(x)
end
class B
  def method_missing(nm, *a) = nm == :mk ? K.new(a[0]) : super
  def respond_to_missing?(nm, priv = false) = nm == :mk || super
end
class Q
  def initialize(n) = (@n = n)
  def q = @n + 1
  def self.make(n) = new(n)
end
def twice(x) = x * 2

m = B.new.method(:mk)
p [m][0].call(3).n
p [A.new.method(:mk), B.new.method(:mk)].map { |f| f.call(4).n }
p({ b: m }[:b].call(5).n)
p (method(:twice) >> Q.method(:make)).call(3).q
