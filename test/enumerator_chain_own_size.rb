# Enumerator::Chain#size asks each source for its own size, a program's class too
class One
  include Enumerable
  def each = yield(7)
  def size = 1
end
class NoSize
  include Enumerable
  def each = yield(7)
end
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue NoMethodError, TypeError => e
  puts "#{n}: #{e.class}: #{e.message.sub(/#<(\w+).*>/, '\1')}"
end
t("new") { Enumerator::Chain.new(One.new, [1, 2]).size }
t("new1") { Enumerator::Chain.new(One.new).size }
t("chain") { [1].chain(One.new).size }
t("plus") { ([1].each + One.new).size }
t("user recv") { One.new.chain([1, 2]).size }
t("none") { [1].chain(NoSize.new).size }
t("nil size") { [1].chain([3].select).size }
t("plain") { [1].chain([2, 3], { a: 1 }, 1..4).size }
class Inf
  include Enumerable
  def each = yield(7)
  def size = Float::INFINITY
end
class Str
  include Enumerable
  def each = yield(7)
  def size = "3"
end
class Rd
  include Enumerable
  def size = @size
  def initialize = @size = 4
  def each = yield(7)
end
S = Struct.new(:a, :b)
class S2 < Struct.new(:a, :b)
  def size = 10
end
t("inf") { [1].chain(Inf.new).size }
t("str") { [1].chain(Str.new).size }
t("struct") { [1].chain(S.new(1, 2)).size }
t("own struct") { [1].chain(S2.new(1, 2)).size }
t("nested") { ([1].chain(One.new) + [2]).size }
t("boxed") { [[1].chain(One.new), 1][0].size }
class Ar
  include Enumerable
  attr_reader :size
  def initialize(n) = @size = n
  def each = yield(7)
end
class Opt
  include Enumerable
  def each = yield(7)
  def size(n = 6) = n
end
class Gone < One
  undef size
end
t("reader") { [1].chain(Ar.new(4)).size }
t("reader nil") { [1].chain(Ar.new(nil)).size }
t("undef") { [1].chain(Gone.new).size }
t("optional") { [1].chain(Opt.new).size }
class Bag < Array
  def size = 99
end
class HBag < Hash
  def size = 98
end
class Loud < One
  def size = raise("asked")
end
t("array subclass") { b = Bag.new; b << 1; Enumerator::Chain.new([1], b).size }
t("hash subclass") { Enumerator::Chain.new([1], HBag.new).size }
t("infinite first") { Enumerator.new(Float::INFINITY) { }.chain(Loud.new).size }
t("endless first") { (1..).chain(Loud.new, [3].each).size }
t("unsized after") { (1..).chain(NoSize.new).size }
t("unsized before") { [1].chain(NoSize.new, 1..).size }
class NoLen < Array
  undef_method :size
end
class HNoLen < Hash
  undef_method :size
end
t("array undef") { Enumerator::Chain.new([1], NoLen.new([1, 2])).size }
t("hash undef") { Enumerator::Chain.new([1], HNoLen.new).size }
