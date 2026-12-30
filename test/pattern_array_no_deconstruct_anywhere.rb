# no class here has a deconstruct
class ToA
  def to_a = [1, 2]
end
[ToA.new, [1, 2], 3].each do |o|
  r = case o
      in [x, y] then [x, y]
      in [ToA => t, *] then t
      else :none
      end
  p r
end
n = [[ToA.new, 1], [[5, 6], 2]].map { |o| case o; in [[a, b], c] then [a, b, c]; else :none; end }
p n
