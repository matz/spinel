# Hash takes zip from Enumerable: called without a receiver in a class under it.
class Pairs < Hash
  def one(x) = zip(x)
  def none = zip
  def known = defined?(zip)
end
class Spread < Hash
  def with(*a) = zip(*a)
  def walk(x, &b) = zip(x, &b)
end
class OwnZip < Pairs
  def zip(*a) = [:own, a.size]
end
class NoZip < Hash
  undef_method :zip
  def one(x) = zip(x)
end

h = Pairs.new
h[:a] = 1
h[:b] = 2
p h.one([7, 8]), h.one({ q: 1 }), h.none, h.known
w = Spread.new
w[:a] = 1
p w.with([7], [8, 9]), w.with
p w.walk([5]) { |x| p x }
p w.walk([5])
o = OwnZip.new
o[:a] = 1
p o.one([1])
n = NoZip.new
n[:a] = 1
begin
  n.one([1])
rescue NoMethodError => e
  puts e.name
end
