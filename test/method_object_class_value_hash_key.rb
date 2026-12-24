# Two Method objects of one class method, one bound on the constant and one
# on a class value read back out of a box, are one Hash key, as CRuby's
# Method#== and #hash have it; another method or another class is not
class Source
  def self.read = 42
  def self.write = 1
end
class Other
  def self.read = 7
end
a = Source.method({ k: :read, j: :emi }[:k])
k = Source
k = nil if ARGV.size > 99
b = k.method(:read)
h = {}
h[a] ||= a
h[b] ||= b
p h.size
p a == b, b == a, a.eql?(b), a.hash == b.hash
w = k.method(:write)
p a == w, w == Source.method(:write)
o = Other
o = nil if ARGV.size > 99
r = o.method(:read)
p a == r, r == Other.method(:read)
p [a, b, w, Source.method(:write), r].uniq.size
p b.call, r.call
