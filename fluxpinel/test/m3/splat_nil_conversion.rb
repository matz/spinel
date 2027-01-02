# A nil to_a declines conversion, while a nil operand spreads no elements.
class Source
  def initialize(value)
    @value = value
  end

  def to_a
    puts "convert"
    @value
  end
end

def collect(*xs)
  xs
end

s = Source.new(nil)
p [*s].first.equal?(s)
p collect(*s).first.equal?(s)
p collect(1, *s, 3).map { |x| x.equal?(s) ? :source : x }
p [*nil], [*Source.new([4, 5])]
begin
  collect(*Source.new(false))
rescue TypeError => error
  p error.class
end
