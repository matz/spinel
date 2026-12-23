include Comparable
class Hash
  def <=>(o) = o.is_a?(Hash) ? size <=> o.size : nil
end
class Box
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def inspect = "Box(#{v})"
end
a = {x: 1, y: 2, z: 3}
lo = {a: 1}
hi = {a: 1, b: 2}
p a.between?(lo, hi)
p a.clamp(lo, hi)
p({q: 1}.between?(lo, hi))
xs = [a, 1]
p xs[0].between?(lo, hi)
p xs[0].clamp(lo, hi)
p Box.new(2).between?(Box.new(1), Box.new(3))
p Box.new(5).clamp(Box.new(1), Box.new(3))
p Box.new(1) < Box.new(2)
p Box.include?(Comparable)
p Hash.include?(Comparable)
p 3.clamp(1, 2)
p "b".between?("a", "c")
begin
  a.clamp(lo, 1)
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
