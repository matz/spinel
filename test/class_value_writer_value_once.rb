# A class writer on a class value whose class only the run gives: the value
# runs once, after the receiver and before the class is asked for the writer,
# whatever its type and that of the slot.
Cell = Struct.new(:a)
class Base
  @count = 1
  @label = "base"
  @rate = 0.5
  class << self
    attr_accessor :features, :tag, :count, :label, :rate
    def inherited(sub)
      super
      sub.features = features.to_h.map { |k, v| puts "map #{k} #{sub}"; [k, v.dup] }.to_h
    end
    def fill(sub, n)
      sub.count = [1, 2, n].sum { |x| print "s"; x }
      sub.label = %w[a b].map { |s| print "l"; s * n }.join("-")
      sub.rate = [n, 2].map { |x| print "r"; x / 4.0 }.sum
      puts
      [sub.count, sub.label, sub.rate]
    end
  end
  self.features = { a: [1], b: [2] }
  def self.kind = self
end
class V0 < Base; @count = 5; end
class V1 < V0; @label = "v1"; end
class V2 < V1; @rate = 2; end
class Plain; def self.kind = self; end
V2.features[:a] << 9
p Base.features, V0.features, V1.features, V2.features
p Base.fill(V0, 3), Base.fill(V1, 4), Base.fill(Base, 5)

class Base
  def made(x) = (puts "made #{x.class}"; x)
  def which = (puts "which"; self.class)
  def set(i)
    r = case i
        when 0 then which.tag = made(1 + i)
        when 1 then which.tag = made([1, nil][i])
        when 2 then which.tag = made("a" + "b")
        when 3 then which.tag = made(1.5 * i)
        when 4 then which.tag = made([i, "x"])
        when 5 then which.tag = made({ i => :v })
        when 6 then which.tag = made(1..i)
        when 7 then which.tag = made(:"s#{i}")
        when 8 then which.tag = made(->(q) { q + i })
        when 9 then which.tag = puts("nil value")
        when 10 then which.tag = "t#{i}"
        when 11 then which.tag = made(String)
        when 12 then which.tag = self.class
        when 13 then which.tag = i > 3 && made(true)
        when 14 then which.tag = (i.even? ? made(2) : made("odd"))
        when 15 then which.tag = made(Cell.new(i))
        when 16 then which.tag = made(Rational(i, 3))
        end
    r = r.call(1) if r.is_a?(Proc)
    r = r.a if r.is_a?(Struct)
    r
  end
  def typed(n)
    which.count = made(n + 1)
    which.count += 1
    which.label = made("n#{n}").upcase
    which.label << "!"
    which.rate = made(n) / 2.0
    [self.class.count, self.class.label, self.class.rate]
  end
  def failing
    which.tag = Integer("zz")
  rescue ArgumentError => e
    [e.message, self.class.tag]
  end
  def raising
    which.tag = raise("no value")
  rescue RuntimeError => e
    e.message
  end
  def frozen_set
    which.tag = made(4)
  rescue FrozenError => e
    e.message
  end
end
17.times { |i| p [V0, V2][i % 2].new.set(i) }
p V0.tag.class, V1.tag, V2.tag
p V0.new.typed(3), V1.new.typed(6), V0.count, V1.label
p V0.new.failing, V1.new.raising
V1.freeze
p V1.new.frozen_set, V1.tag

def give(c, x)
  k = c.kind
  k.tag = [x].map { |q| puts "give #{q}"; q }.first
rescue NoMethodError => e
  e.message
end
p give(V0, 1), give(V2, :two), give(Plain, 3)
def nested(k) = (k.kind.tag = (k.kind.tag = [1].map { |q| puts "in"; q + 1 }.sum) + 1)
p nested(V0), V0.tag
def cond(k, on) = on && (k.kind.tag = [7].map { |q| puts "on"; q }.sum)
p cond(V0, false), cond(V2, true), V2.tag
def many(k) = 3.times { |i| k.kind.label = (0..i).map { |x| x.to_s * 50 }.join }
p many(V0), V0.label.size
def opt(k) = (k.kind.features ||= [1].map { |x| puts "opt"; x }; k.kind.features = nil; k.kind.features ||= [2].map { |x| puts "opt2"; x })
p opt(V2), V2.features
