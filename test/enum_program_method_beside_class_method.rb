module Enumerable
  def minimum(key) = map(&key).min
  def excluding(*xs) = reject { |e| xs.include?(e) }
end

class Rel
  def minimum(col) = col
end

class Array
  def excluding(*xs) = self - xs
end

def pick(x) = x.minimum(:abs)

k = ARGV.size
p Rel.new.minimum(1)
p pick([[1, -2], 1..3][k])
p pick([Rel.new, [1, -2]][k])
p pick([Rel.new, [1, -2]][k + 1])
p [1, 2, 3].excluding(2)
p (1..4).excluding(1, 4)
