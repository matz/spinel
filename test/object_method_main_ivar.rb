# A method of a reopened Object that main runs reads and writes main's own
# instance variables.
class Object
  def put(v) = @a = v
  def got = @a
  def has = defined?(@a)
  def two = (@c, @d = 1, 2)
end
p has
put(1.5)
p @a, got, has
put("s")
p @a, got
put(nil)
p @a, got, has
put([1])
@a << 2
p @a, got
@a = 10
p got
class K
  attr_reader :a, :c, :d
end
k = K.new
k.put(3)
p k.a, @a, k.two, k.c, @c
p two, @c, @d
[self, k].each { |x| x.instance_variable_set(:@q, 3) }
p @q
K.put(7)
p K.got, got
