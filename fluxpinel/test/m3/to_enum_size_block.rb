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

cnt = 5
es = Object.new.to_enum(:each) { cnt }
p [es.with_index.size, es.with_index(10).size, es.each_with_index.size]
p [es.each_slice(1).size, es.each_slice(2).size, es.each_slice(5).size, es.each_slice(6).size]
p [es.each_cons(1).size, es.each_cons(2).size, es.each_cons(5).size, es.each_cons(6).size]
p [es.with_index.each_slice(2).with_index.size, es.each_slice(2).each_cons(2).size]
cnt = 0
p [es.with_index.size, es.each_slice(2).size, es.each_cons(2).size]
cnt = nil
p [es.with_index.size, es.each_slice(2).size, es.each_cons(2).size]
cnt = Float::INFINITY
p [es.with_index.size, es.each_slice(2).size, es.each_cons(2).size]
cnt = 1000000000000000000000000000000
p [es.each_slice(2).size, es.each_cons(2).size]

ef = Object.new.to_enum(:find) { 4 }
p [ef.with_index.size, ef.each_slice(2).size]

en = Enumerator.new(5) { |y| 5.times { |i| y << i } }
p [en.with_index.size, en.each_slice(2).size, en.each_cons(2).size]
ep = Enumerator.new(-> { 5 }) { |y| 5.times { |i| y << i } }
p [ep.with_index.size, ep.each_slice(2).size, ep.each_cons(2).size]

e_nosize = Object.new.to_enum(:each)
p [e_nosize.with_index.size, e_nosize.each_slice(2).size, e_nosize.each_cons(2).size]
