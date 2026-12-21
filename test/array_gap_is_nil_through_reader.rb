# A store past the end of an Array a method answers leaves nil in the gap,
# which the walks over the method's answer see: a memoized reader, `||=` or
# `=` at the tail, a `return`, a reader of a reader, a class method.
  class Ints
    def memo = (@memo ||= [1])
    def outer = memo
    def early
      return @early if @early
      @early = [1]
    end
    def fill
      memo[3] = 5
      early.insert(3, 5)
    end
    def walk
      a = nil
      [memo, outer, early].each { |x| p x }
      a = memo
    a.each { |x| p x }
    p a.map(&:class), a.select(&:nil?), a.to_a.map { |x| x.nil? }, a.fetch(1)
    a.each_with_index { |x, i| p [i, x] }
    p a.inject(0) { |s, x| s + (x.nil? ? 100 : 1) }
    p a.sort_by { |x| x.nil? ? 0 : 1 }, a.zip(a).map { |_, y| y.class }
    a.each_slice(2) { |s| p s.map(&:nil?) }
    p early.map(&:class), outer.map(&:class)
    end
    def self.table = (@table ||= [1])
    def self.fill = table[3] = 5
    def self.walk = table.map(&:class)
  end
  o = Ints.new
  o.fill
  o.walk
  Ints.fill
  p Ints.walk
  k = Ints.new
  k.outer[3] = 5
  p k.memo.map(&:class)
  k.memo.each { |x| p x }
  class Floats
    def memo = (@memo ||= [1.5])
    def outer = memo
    def early
      return @early if @early
      @early = [1.5]
    end
    def fill
      memo[3] = 5.0
      early.insert(3, 5.0)
    end
    def walk
      a = nil
      [memo, outer, early].each { |x| p x }
      a = memo
    a.each { |x| p x }
    p a.map(&:class), a.select(&:nil?), a.to_a.map { |x| x.nil? }, a.fetch(1)
    a.each_with_index { |x, i| p [i, x] }
    p a.inject(0) { |s, x| s + (x.nil? ? 100 : 1) }
    p a.sort_by { |x| x.nil? ? 0 : 1 }, a.zip(a).map { |_, y| y.class }
    a.each_slice(2) { |s| p s.map(&:nil?) }
    p early.map(&:class), outer.map(&:class)
    end
    def self.table = (@table ||= [1.5])
    def self.fill = table[3] = 5.0
    def self.walk = table.map(&:class)
  end
  o = Floats.new
  o.fill
  o.walk
  Floats.fill
  p Floats.walk
  k = Floats.new
  k.outer[3] = 5.0
  p k.memo.map(&:class)
  k.memo.each { |x| p x }
def top = (@top ||= [1])
i = [3].sum
top[i] = 5
p top.map(&:class)
top.each { |x| p x }

# a `return` inside a loop or a block leaves the method too
class Inner
  def in_while
    @a ||= [1]
    while true
      return @a
    end
    [1]
  end
  def in_each
    @b ||= [1.5]
    [0].each { return @b }
    [1.5]
  end
end
n = Inner.new
n.in_while[3] = 5
n.in_each[3] = 5.0
p n.in_while.map(&:class), n.in_each.map(&:class)
n.in_while.each { |x| p x }

# `&&=` writes the slot too: a nil held in a variable, and a gap
class Rewrite
  def initialize = @a = [1, 2]
  def a = @a
  def put(v) = @a &&= [7, v]
end
class Regap
  def initialize = @b = [1, 2]
  def b = @b
  def gap = (@b &&= [1])[3] = 5
end
r = Rewrite.new
h = {1 => 2}
r.put(h[9])
p r.a[1], r.a.map(&:class)
r.a.each { |x| p x }
g = Regap.new
g.gap
p g.b.map(&:class)

# past the depth the `return` walk reads, the answer is taken as able to hold nil
class Deep
  def a
    @a ||= [1]
    while true
      if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then if true then return @a end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end end
    end
    [2]
  end
end
d = Deep.new
d.a[3] = 5
p d.a.map(&:class)
