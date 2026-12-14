# A boxed Hash reaching a parameter an RBS signature types as a Hash with
# scalar values (through a version entry whose argument is boxed, as the
# callers pass a Hash and an Integer) is converted, not cast: an empty `{}`
# becomes an empty Hash of the parameter's kind, a Hash of other entries is
# rebuilt, and an Integer is the seed's TypeError.
class Widget41
end
class Gadget41
  def initialize
    @w = Widget41.new({})
    @v = Valve41.new({1 => 2})
    @n = Nozzle41.new({})
    @t = Tap41.new({})
  end
  def w = @w
  def v = @v
  def n = @n
  def t = @t
end
class Valve41
end
class Nozzle41
end
class Tap41
end
begin
  Gadget41.new
rescue ArgumentError => e
  puts "early: #{e.class}"
end
class Widget41
  # @rbs (Hash[String, String] values) -> void
  def initialize(values)
    @values = {}
    values.each { |key, value| @values[key.to_s] = value }
  end
  def to_h = @values
end
class Valve41
  # @rbs (Hash[Integer, Integer] values) -> void
  def initialize(values)
    @sum = 0
    values.each { |k, v| @sum += k + v }
  end
  def sum = @sum
end
class Nozzle41
  # @rbs (Hash[String, Integer] values) -> void
  def initialize(values)
    @size = values.size
  end
  def size = @size
end
class Tap41
  # @rbs (Hash[Integer, String] values) -> void
  def initialize(values)
    @s = values.map { |k, v| "#{k}#{v}" }.join(",")
  end
  def s = @s
end
class Sprocket41
  def initialize(count) = @count = count
end
k = ARGV.empty? ? Sprocket41 : Widget41
p k.new(3).class
k2 = ARGV.empty? ? Sprocket41 : Valve41
p k2.new(4).class
k3 = ARGV.empty? ? Sprocket41 : Nozzle41
p k3.new(5).class
g = Gadget41.new
k4 = ARGV.empty? ? Sprocket41 : Tap41
p k4.new(6).class
p g.w.to_h, g.v.sum, g.n.size, g.t.s
p Tap41.new({1 => "a", 2 => "b"}).s
p Widget41.new({"a" => "b"}).to_h
