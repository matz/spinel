# Array#max, min, minmax and sort with a number beside an object with coerce.
class Span
  def initialize(v)
    @v = v
  end

  def <=>(other)
    @v <=> other
  end

  def coerce(other)
    [other, @v]
  end

  def to_s
    "Span(#{@v})"
  end
end

class SpanNil
  def initialize(v)
    @v = v
  end

  def <=>(other)
    @v <=> other
  end

  def coerce(other)
    nil
  end
end

class StrBox
  def initialize(s)
    @s = s
  end

  def <=>(other)
    @s <=> other
  end

  def to_s
    "StrBox(#{@s})"
  end
end

d = Span.new(0.001)
puts [d, 0].max
puts [0, d].max
puts [d, 0].min
puts [d, 0].minmax.map(&:to_s).join(",")
puts [d, 0].sort.map(&:to_s).join(",")
puts [d, 0].max(1).map(&:to_s).join(",")
puts [d, 1.5].max
puts [d, Float::INFINITY].max
puts [StrBox.new("a"), "b"].max
begin
  [SpanNil.new(1), 0].max
rescue ArgumentError => e
  puts e.class
end
