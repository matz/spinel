require_relative "rangec"
p RangeC.make(1, 3, false), RangeC.make(1, 3, true)
p RangeC.make("a", "c", false), RangeC.make(1.5, 2, true)
p RangeC.make(nil, 3, false), RangeC.make(1, nil, false)
[1..3, 1...3, "a".."b", :a..:c, 1.5...2, (1..), (..1), [1, 2], 5].each do |r|
  p RangeC.parts(r)
end
begin
  RangeC.make(1, "a", false)
rescue ArgumentError => e
  p e.message
end
class Bounds
  def begin = 3
  def end = 8
  def exclude_end? = true
end
class Ends
  def begin = 3
  def end = 8
end
p RangeC.parts(Bounds.new), RangeC.parts(Ends.new)
p RangeC.parts((1..4).step(2))
p RangeC.parts(RangeC.make(nil, nil, false))
