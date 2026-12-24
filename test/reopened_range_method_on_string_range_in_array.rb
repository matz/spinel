class Range
  def count_it = :rng
end
r = ("a".."c")
x = [r, 1..3].first
p x.count_it
