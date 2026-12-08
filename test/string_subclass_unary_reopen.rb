# A String reopening's -@, +@ and dedup are called on a String subclass instance
class Dd < String; end
class String
  def -@ = :neg
  def +@ = :pos
  def dedup = :reopened
end
p(-Dd.new("a"))
p(+Dd.new("b"))
p Dd.new("d").dedup
d = Dd.new("e").freeze
p(-d, +d, d.dedup)
p(-"s", +"s", "s".dedup)
