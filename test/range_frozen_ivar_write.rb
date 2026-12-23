# a reopened Range method that writes an instance variable raises FrozenError on each kind of Range
class Range
  def mark = (@m = 1)
  def keep = (@k ||= 2)
  def rd = @m
end
class Object
  def stamp = (@s = 3)
end
def t
  p yield
rescue FrozenError => e
  puts e.message
end
[(1..2), (1.5..2.5), ("a".."b"), (1..), (nil..2), Range.new("a", "c")].each do |r|
  t { r.mark }
  t { r.keep }
  t { r.stamp }
  t { r.rd }
end
f = (1.5..2.5)
t { f.mark }
t { [[1], "s".dup, Object.new].map(&:stamp) }
