# A comparator block of sort, sort!, min, max, min(n), max(n) and minmax
# is read as CRuby's rb_cmpint reads it: an Integer by itself, a Float, a
# Rational or a Bignum by its sign, and anything else by `> 0` and `< 0`,
# so a String or a Symbol fails the comparison with 0 and an Array or true
# has no `>`.

def show
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

a = [3, 1, 2]
show { a.min { |x, y| x.to_s } }
show { a.max { |x, y| x.to_s } }
show { a.sort { |x, y| x.to_s } }
show { a.min(2) { |x, y| x.to_s } }
show { a.max(2) { |x, y| x.to_s } }
show { a.minmax { |x, y| x.to_s } }
show { a.dup.sort! { |x, y| "s" } }
show { a.min { |x, y| [x] } }
show { a.sort { |x, y| :a } }
show { a.min { |x, y| true } }
show { a.max { |x, y| false } }
show { a.sort { |x, y| 1..2 } }
show { a.min { |x, y| (x - y) * 0.5 } }
show { a.sort { |x, y| (y - x).to_r } }
show { a.sort { |x, y| 2**70 * (x <=> y) } }
show { (1..3).min { |x, y| "s" } }
show { (1..3).sort { |x, y| "s" } }
show { {a: 2, b: 1}.min { |x, y| "s" } }
show { a.each.max { |x, y| "s" } }
show { %w[b a c].sort { |x, y| x } }

# an answer of the program's own class is asked its `>` and `<`
class Sign
  def initialize(v) = @v = v
  def >(o) = @v > o
  def <(o) = @v < o
end
show { a.sort { |x, y| Sign.new(y - x) } }
show { a.min { |x, y| Sign.new(x - y) } }
show { a.max { |x, y| Sign.new(x - y) } }

class Level
  include Comparable
  def initialize(v) = @v = v
  def <=>(o) = @v <=> o
end
show { a.sort { |x, y| Level.new(x - y) } }
show { a.max { |x, y| Level.new(x - y) } }
