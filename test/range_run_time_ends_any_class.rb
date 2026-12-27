# A Range whose ends are known at run time only, of Integers at one call and Strings, Floats or Symbols at another:
# every use of it takes the ends as they are, under --int-overflow=promote too
def t = (p yield) rescue p($!.class, $!.message)
def size(a, b) = (a..b).size
def new3(a, b, x) = Range.new(a, b, x)
def pick(a, b, x) = (x ? (a...b) : (a..b)).to_a
def each(a, b)
  (a..b).each { |v| p v }
end
def inc(a, b, v) = (a..b).include?(v)
def cov(a, b, v) = (a..b) === v
def ends(a, b)
  r = a..b
  [r.begin, r.end, r.first(1), r]
end
def step(a, b) = (a..b).step(2).to_a
def rev(a, b) = (a..b).to_a.reverse.join
def loc(a)
  lo, hi = a
  (lo..hi).to_a
end
def loc2(h)
  lo = h[:lo]
  hi = h[:hi]
  (lo..hi).map { |x| x }
end
class K
  attr_reader :lo, :hi
  def initialize(a, b) = (@lo = a; @hi = b)
  def r = @lo..@hi
  def r2 = (lo..hi)
end
[[1, 3], ["a", "c"], [1, 2.5], [nil, nil], [1.5, 2.5], [:a, :c]].each do |a, b|
  t { size(a, b) }
  t { new3(a, b, true) }
  t { new3(a, b, false).to_a } unless a.nil?
  t { pick(a, b, true) } unless a.nil?
  t { each(a, b) } unless a.nil?
  t { inc(a, b, a) }
  t { cov(a, b, b) }
  t { ends(a, b) } unless a.nil?
  t { step(a, b) } unless a.nil? || a.is_a?(String) || a.is_a?(Symbol) || b.is_a?(Float)
  t { rev(a, b) } unless a.nil?
  t { loc([a, b]) } unless a.nil?
  t { loc2({ lo: a, hi: b }) } unless a.nil?
  t { K.new(a, b).r }
  t { K.new(a, b).r2 }
end
