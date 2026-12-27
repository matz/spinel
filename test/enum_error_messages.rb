# errors of a program's Enumerable's to_h, of ordering objects with no <=>, and of a power too large
def msg
  p yield
rescue ArgumentError, TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
class W
  include Enumerable
  def initialize(*a) = @a = a
  def each = @a.each { |x| yield x }
end
w = W.new(:a, :b)
msg { w.to_h { |k| [k, k.to_s, 1] } }
msg { w.to_h { |k| 5 } }
msg { w.to_h { |k| nil } }
msg { w.to_h }
msg { W.new([:a, 1], [:b, 1, 2]).to_h }
msg { W.new([:a, 1], [:b, 2]).to_h }
msg { w.to_h { |k| [k, 1] } }
# (an Array's name the element's place)
msg { [:a].to_h { |k| 5 } }
msg { [[:a, 1], [:b]].to_h }
msg { [[:a, 1], 3].to_h }

two = [BasicObject.new, BasicObject.new]
msg { two.max }
msg { two.min }
msg { two.minmax }
msg { two.sort }
msg { W.new(*two).max }
msg { W.new(*two).sort }
msg { [1, BasicObject.new].max }
class Ranked < BasicObject
  def initialize(n) = @n = n
  def n = @n
  def <=>(o) = @n <=> o.n
end
class Blank < BasicObject; end
p [Ranked.new(1), Ranked.new(3), Ranked.new(2)].max.n
msg { [Blank.new, Blank.new].max }
msg { [3, "a"].max }
msg { [3, nil].sort }

msg { (2**64) ** 1000000000000 }
msg { (2**64) ** (2**64) }
