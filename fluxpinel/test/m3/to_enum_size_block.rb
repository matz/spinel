# the size block of to_enum and enum_for
class Array
  def ex = (block_given? ? 1 : to_enum(:ex) { size })
end
a = [1, 2, 3]
e = a.ex
p e.size
a << 4
p e.size

class Foo
  def initialize(n) = @n = n
  attr_accessor :n

  def each_n(a, b = 2)
    return to_enum(:each_n, a, b) { |*args| p [self.class, args]; @n * a * b } unless block_given?
    @n.times { |i| yield i }
  end

  def enum_n = enum_for(:each_n, 3) { |x| x + @n }
  def nil_size = to_enum(:each_n) { nil }
  def plain = to_enum(:each_n, 1)
  def plain_each = to_enum
end

f = Foo.new(2)
p f.each_n(5).size
f.n = 10
p f.each_n(5, 3).size
e = f.enum_n
p e.size
f.n = 1
p e.size
p f.nil_size.size
p f.plain.size
p f.plain_each.size
o = Object.new
p o.to_enum(:foo) { self.equal?(o) }.size
p [4, 5].to_enum(:each_slice, 2) { |n| 7 + n }.size
p [4, 5].each_slice(2).size
