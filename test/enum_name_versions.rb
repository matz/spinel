# A name of Enumerable's that a class defines, undefines or removes after its objects are made is Enumerable's until
# then, for a receiver of a known class and for a boxed one.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
end
class S1 < Bag; end
class S2 < Bag; end
def pick(i) = [Bag.new(1, 2), S1.new(3, 4), S2.new(5, 6), [7, 8]][i]
K = S1.new(3, 4)
def try = yield rescue $!.class
def m(v) = try { v.map { |x| [x] } }
def f(v) = try { v.first(1) }
def d(v) = try { v.detect { |x| x > 0 } }
def z(v) = try { v.zip([1, 2]) }
def r(v) = try { v.each_with_object([]) { |x, a| a << x } }
def typed = [K.map { |x| [x] }, K.first(1), K.detect { |x| x > 0 }]
def go
  4.times { |i| p [m(pick(i)), f(pick(i)), d(pick(i)), z(pick(i)), r(pick(i))] }
  p try { typed }
end
go
class S1
  def map = ["re", yield(1)]
  def first(n) = [:f, *super]
end
class S2
  undef_method :map, :zip
end
go
class Bag
  def map = [:bag, yield(0)]
  def each_with_object(m) = [:ewo, m]
end
class S1
  def map = [:again, yield(0)]
  undef_method :detect
end
go
class S1
  remove_method :map
  remove_method :first
end
go
class S3 < Bag
  undef_method :first, :zip
end
def missing(v) = [f(v), z(v)]
p missing(S3.new(7)), missing(S1.new(8))
class S3
  def method_missing(n, *a) = [:mm, n, a.size]
  def respond_to_missing?(*) = true
end
p missing(S3.new(7)), missing(S1.new(8))
