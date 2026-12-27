# A method which a program gives Time, Range or an exception gives its
# Integer or Float or nil to a direct call.
class Time
  def ==(o) = o.to_i > 0 ? 1 : nil
  def half(o) = o.to_i > 0 ? 0.5 : nil
end
class Range
  def first_of(o) = o > 0 ? 1 : nil
end
class Exception
  def code(o) = o > 0 ? 7 : nil
end
a, b = Time.at(0), Time.at(1)
p a == b, b == a
x = (a == b)
y = (b == a)
p x, y, x.nil?, y.nil?
p [a == b, b == a]
p(a == b ? "yes" : "no")
p(b == a ? "yes" : "no")
puts "#{(a == b).inspect} #{(b == a).inspect}"
p((b == a) || 2)
p a.half(b), b.half(a)
r = (1..2)
p r.first_of(1), r.first_of(0)
e = RuntimeError.new("m")
p e.code(1), e.code(0)
