# Kernel#Array of an Enumerator gives its elements, as Enumerator#to_a does.
e = Enumerator.new { |y| y << 1; y << 2; y.yield 3, 4 }
p Array(e)
class Box
  include Enumerable
  def each; yield :a; yield :b; end
end
p Array(Box.new.to_enum)
p Array(Box.new.each_slice(1))
p Array(Enumerator.product([1, 2], [3]))
p Array((1..3).each_entry)
x = [nil, [9].each][1]
p Array(x)
p Array([1, 2].map)
p Array({a: 1}.each)
p Array("ab".each_char)
p Array(1.step(2.0, 0.5))
p Array((1..2).lazy.map { |v| v * 2 })
en = [7, 8].each
en.next
p Array(en)
def f(v) = Array(v)
p f([1].each), f(nil), f(3)
p Array([1, 2].each)
p Array((1..4).each_slice(2))
p Array([1].each + [2])
p Array(1.step(7, 3))
e = [3, 4].each_with_index
p Array(e)
p Array(nil)
p Array([5])
p Array(1..2)
