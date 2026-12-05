# A Hash.new default block in a method of a by-value class reads the
# method's self: an ivar, a method of the class, a String ivar.

class Memo
  def initialize(n) = @n = n
  def table = Hash.new { |h, k| h[k] = k * @n }
end

class Label
  def initialize(prefix, n)
    @prefix = prefix
    @n = n
  end

  def scale(k) = k * @n
  def names = Hash.new { |h, k| h[k] = "#{@prefix}-#{k}" }
  def sizes = Hash.new { |h, k| h[k] = scale(k.length) }
end

class Box
  attr_reader :n

  def initialize(n) = @n = n
  def bump = @n += 1
  def table = Hash.new { |h, k| k + @n }
end

p Memo.new(5).table[2]
t = Memo.new(3).table
GC.start
p [t[1], t[4], t]

l = Label.new("tag", 10)
names = l.names
GC.start
p names[:a]
p names["b"]
p l.sizes["four"]

b = Box.new(1)
bt = b.table
b.bump
p bt[10]
