# A class that includes both Comparable and Enumerable
class Ver
  include Comparable
  include Enumerable
  attr_reader :parts
  def initialize(*parts) = @parts = parts
  def each(&) = parts.each(&)
  def <=>(o) = parts <=> o.parts
  def inspect = "v#{parts.join(".")}"
end
class Rev < Ver
  include Enumerable
  include Comparable
end
[Ver, Rev].each do |k|
  a, b = k.new(1, 2), k.new(1, 10)
  p a < b, a <= b, a > b, a >= b, a == k.new(1, 2), a != b, a.between?(a, b), a.clamp(b, b), a.clamp(b..)
  p [b, a].sort, [a, b].max, a.sort, a.to_a, a.map { |x| x + 1 }, a.include?(2), a.sum, a.first, a.min, a.sort_by { |x| -x }, a.to_set.size
  p %i[< between? clamp].map { |m| a.public_send(m, *([b] * (m == :< ? 1 : 2))) }, a.method(:<).call(b), a.method(:<).owner
end
o = Object.new
def o.each = yield(1)
def o.<=>(x) = -1
o.extend(Comparable, Enumerable)
p o < Object.new, o.to_a
class List; include Enumerable; def each = yield(7); end
begin
  List.new < 1
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "")
end
