# `e.each { }` on a boxed Enumerator with a block that may break answers what the walk answers (a collector's
# Enumerator, `to_enum(:odds)`, the method's value), as the block without a break does, not the Enumerator.
class Array
  def odds
    return to_enum(:odds) unless block_given?
    select { |x| yield(x) }
  end
end
e = [1, 2, 3].odds
p e.each { |r| break [] if ARGV.size > 99; r.odd? }
p e.each { |*r| break [] if ARGV.size > 99; r.first.odd? }
p e.each { |r| break [:b] if r == 2; r.odd? }
v = ARGV.empty? ? [4, 5] : "s"
p v.each { |x| break x if x > 9 }
g = Enumerator.new { |y| y << 1; y << 2; :done }
g = nil if ARGV.size > 99
p g.each { |x| break :early if x > 5 }
p g.each { |x| break :early if x > 1 }
h = ARGV.empty? ? { a: 1 } : 3
p h.each { |k, val| break k if val > 9 }
m = [3, 4].map
p m.each { |x| break 0 if x > 9; x * 2 }
