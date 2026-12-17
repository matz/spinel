class Paint
  def color(x) = [:paint, x]
end

class Brush < Paint
  def color(x) = [:brush, x]
end

class Tint < Paint
end

class Blank
end

b = Brush.new
p b.color(1)
p Paint.new.color(2)
[true, false].each do |pick|
  m = (pick ? Paint : Brush).instance_method(:color)
  p m.bind_call(b, "blue")
end

# Tint inherits the method. Its owner is still Paint.
m = (ARGV.empty? ? Tint : Brush).instance_method(:color)
p m.owner, m.bind_call(Paint.new, "red")
begin
  missing = (ARGV.empty? ? Blank : Paint).instance_method(:color)
  p missing.bind_call(b, "green")
rescue NameError => e
  p e.class, e.name, e.receiver
end

# An alias can be the only reference to its original method.
class BaseColor
  def pigment = :gold
  alias shade pigment
end
class Gold < BaseColor
  undef_method :pigment
end
shade = (ARGV.empty? ? Gold : BaseColor).instance_method(:shade)
p shade.name, shade.owner, shade.bind_call(Gold.new)
begin
  hidden = (ARGV.empty? ? Gold : BaseColor).instance_method(:pigment)
  p hidden.bind_call(Gold.new)
rescue NameError => e
  p e.name, e.receiver
end

# Keywords for one possible target do not specialize an unchosen method.
class Named
  def describe(x:) = [:named, x]
end
class Counted < Named
  def describe(x) = x + 1
end
dynamic = (ARGV.empty? ? Named : Counted).instance_method(:describe)
p dynamic.bind_call(Counted.new, x: 4)
