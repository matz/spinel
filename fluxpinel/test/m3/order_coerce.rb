# Array#max, min, minmax, sort and nmin with a number beside an object that
# has coerce, infinite? or the String#<=> fallback (rb_invcmp).
class Span
  def initialize(v) = @v = v
  def <=>(o) = @v <=> o
  def coerce(o) = [o, @v]
  def inspect = "Span(#{@v})"
end

class SpanNil
  def initialize(v) = @v = v
  def coerce(_) = nil
end

class SpanPriv
  def initialize(v) = @v = v
  def <=>(o) = @v <=> o
  def inspect = "SpanPriv(#{@v})"
  private
  def coerce(o) = [o, @v]
end

class SpanMiss
  def initialize(v) = @v = v
  def <=>(o) = @v <=> o
  def method_missing(m, *a) = m == :coerce ? [a[0], @v] : super
  def respond_to_missing?(m, _) = m == :coerce
  def inspect = "SpanMiss(#{@v})"
end

class SpanMissFalse
  def initialize(v) = @v = v
  def method_missing(m, *a) = m == :coerce ? [a[0], @v] : super
  def respond_to_missing?(_, _) = false
end

class StrBox
  def initialize(s) = @s = s
  def <=>(o) = @s <=> o
  def inspect = "StrBox(#{@s})"
end

def check(label)
  puts "#{label}: #{yield.inspect}"
rescue StandardError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

d = Span.new(0.001)
check("max [d, 0]") { [d, 0].max }
check("max [0, d]") { [0, d].max }
check("min [d, 0]") { [d, 0].min }
check("minmax [d, 0]") { [d, 0].minmax }
check("sort [d, 0]") { [d, 0].sort }
check("sort [0, d]") { [0, d].sort }
check("max(1) [d, 0]") { [d, 0].max(1) }
check("min(1) [d, 0]") { [d, 0].min(1) }
check("max [d, 1.5]") { [d, 1.5].max }
check("max [d, 1r/2]") { [d, 1r / 2].max }
check("max [d, 2**70]") { [d, 2**70].max }
check("max [d, inf]") { [d, Float::INFINITY].max }
check("max [nil_c, 0]") { a = [SpanNil.new(1), 0]; a.max }
check("max [priv, 0]") { [SpanPriv.new(0.001), 0].max }
check("max [miss, 0]") { [SpanMiss.new(0.001), 0].max }
check("max [miss_f, 0]") { a = [SpanMissFalse.new(0.001), 0]; a.max }
check("max [str, b]") { [StrBox.new("a"), "b"].max }
check("sort [str, b]") { [StrBox.new("c"), "b"].sort }
