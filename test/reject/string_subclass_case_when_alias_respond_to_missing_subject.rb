# An alias respond_to_missing? that says yes to to_str: String#=== calls the
# subject's ==, so a String subclass matcher with its own == is refused.
class U
  def rtm(n, p = false) = true
  alias respond_to_missing? rtm
  def ==(o) = true
end
class SS < String
  def ==(o) = true
end
s = SS.new("q")
r = [U.new, "q"].map { |v| case v when s then 1 else 0 end }
p r
