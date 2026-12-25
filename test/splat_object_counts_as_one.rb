# A splat of an object that has no to_a is one argument, counted as one.
class Pt
  attr_reader :n
  def initialize(n) = @n = n
  def inspect = "pt"
  def me(x, y = 3) = p(x.n, y)
  def run = me(*self)
end
def two(x, y) = p(x.n, y)
def one(x) = p(x.n)
def opt(x, y = 7) = p(x.n, y)
def none = p(:none)
def rst(x, *r) = p(x.n, r)
def mid(a, *r, z) = p(a, r.size, z.n)
def key(x, k: 1) = p(x.n, k)
def blk(x, y = 2)
  yield x.n, y
end
def try
  yield
rescue ArgumentError => e
  puts e.message
end
def made
  puts "made"
  Pt.new(9)
end
r = Pt.new(4)
try { two(*r) }
try { one(*r) }
try { opt(*r) }
try { none(*r) }
try { rst(*r) }
try { mid(*r) }
try { mid(1, *r) }
try { key(*r, k: 5) }
try { two(*r, 5) }
try { two(*r, *r) }
try { blk(*r) { |a, b| p a, b } }
try { r.run }
try { two(*made) }
try { one(*made) }
class Base
  def initialize(a, b) = p(a.n, b)
  def sup(a, b = 0) = p(a.n, b)
end
class Sub < Base
  def initialize(o) = super(*o)
  def sup(o) = super(*o)
  def self.build(o) = allocate.sup(o)
end
try { Sub.new(r) }
try { Sub.build(r) }
S = Struct.new(:a, :b)
D = Data.define(:a, :b)
try { p S.new(*r).a.n, S.new(*r).b }
try { D.new(*r) }
def cls(x, y) = p(x, y)
def cls1(x) = p(x)
k = Pt
try { cls(*k) }
try { cls1(*k) }
try { cls(*Comparable) }
e = RuntimeError.new("boom")
try { cls(*e) }
try { cls1(*e) }
try { cls1(*:a.to_proc.lambda?) }
try { cls(*3r) }
class Mm
  def method_missing(n, *a) = n == :to_a ? [1, 2] : super
  def respond_to_missing?(n, all = false) = n == :to_a || super
end
try { cls(*Mm.new) }
class Hidden
  private def to_a = [7, 8]
end
try { cls(*Hidden.new) }
n = [r, nil].last
try { cls1(*n) }
q = ARGV.empty? ? nil : Pt.new(1)
try { cls1(*q) }
l = ->(x, y) { p x.n, y }
try { l.call(*r) }
m = method(:two)
try { m.call(*r) }
try { send(:two, *r) }
pr = proc { |x, y| p x.n, y }
pr.call(*r)
