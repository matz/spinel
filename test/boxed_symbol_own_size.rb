# A size, length or empty? the program gives Symbol answers for a Symbol held beside values of other classes too.
class Symbol
  def size = to_s.length + 80
  def length = nil
  def empty? = "mine"
end
mixed = [:abc, "zz", [1, 2, 3], { a: 1 }]
p mixed.map { |v| v.size }
p mixed.map { |v| v.length }
p mixed.map { |v| v.empty? }
p mixed[0].size, mixed[1].size, :abcd.size
p mixed.sum(&:size)
