# spinel: gc-stress
# A dispatch on a receiver of several classes fills in the defaults a call
# leaves out, and two of them that each build an object (`a = [], b = []`)
# are held while the other is built: the callee receives both, empty.
class Lister
  def initialize(e = [], a = [], b = {})
    @e = e; @a = a; @b = b
  end
  def sizes = [@e.size, @a.size, @b.size]

  def pair(e, a = [], b = [])
    e.each { |x| a << x; b << x.to_s }
    [a, b]
  end

  def named(e, a: [], b: [])
    a << e.size
    [a, b]
  end

  def text(e, a = [], b = +"")
    e.each { |x| a << x; b << x.to_s }
    [a, b]
  end

  def mixed(e, a = [e.size], b = e.map { |x| x.to_s }, c = {})
    [a, b, c]
  end

  def self.make(e, a = [], b = [])
    [e, a, b]
  end

  def with_proc(e, pr = proc { |x| x.to_s }, out = [])
    e.each { |x| out << pr.call(x) }
    out
  end
end

class Other
  def initialize(e = [], a = [], b = {})
    @n = e.size + a.size + b.size
  end
  def sizes = [@n]
  def pair(e, a = [], b = []) = [b, a]
  def named(e, a: [], b: []) = [b, a]
  def text(e, a = [], b = +"") = [a, b]
  def mixed(e, a = [e.size], b = e.map { |x| x.to_s }, c = {}) = [a, b, c]
  def self.make(e, a = [], b = []) = [a, b, e]
  def with_proc(e, pr = proc { |x| x.to_s }, out = []) = out
end

def fill(junk, i)
  junk << [i, i.to_s, [i]]
  junk.shift if junk.length > 8
end

ws = [Lister.new, Other.new, Lister.new]
ks = [Lister, Other, Lister]
junk = []
bad = []
60.times do |i|
  w = ws[i % 3]
  k = ks[i % 3]
  other = i % 3 == 1
  fill(junk, i)
  o = k.new
  fill(junk, i)
  bad << [:new, i] unless o.sizes.all? { |n| n == 0 }
  a, b = w.pair([])
  fill(junk, i)
  bad << [:pair, i] unless a.empty? && b.empty?
  a, b = w.named([])
  fill(junk, i)
  bad << [:named, i] unless a.size + b.size == (other ? 0 : 1)
  a, b = w.text([])
  fill(junk, i)
  bad << [:text, i] unless a.empty? && b.empty?
  a, b, c = w.mixed([i])
  fill(junk, i)
  bad << [:mixed, i] unless a == [1] && b == [i.to_s] && c.empty?
  x, y, z = k.make([i])
  fill(junk, i)
  bad << [:make, i] unless x.size + y.size + z.size == 1
  r = w.with_proc([i])
  fill(junk, i)
  bad << [:with_proc, i] unless r == (other ? [] : [i.to_s])
end
p bad
w = ws[0]
p w.pair([1, 2])
p w.named([1, 2])
p w.text([1, 2])
p w.mixed([1, 2])
p ks[0].make([1, 2])
p w.with_proc([1, 2])
