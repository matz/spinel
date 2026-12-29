# A to_str made by alias has no def of that name: the subject may still
# have it, so a String subclass matcher with its own == is refused.
class SS < String
  def ==(o) = true
end
s = SS.new("q")
class T
  def to_s = "q"
  alias to_str to_s
  def ==(o) = true
end
p(case T.new when s then 1 else 0 end)
