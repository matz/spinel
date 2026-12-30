# An object whose respond_to_missing? answers to_str as the subject: String#===
# calls the subject's ==, so a String subclass matcher with its own == is refused.
class U
  def respond_to_missing?(n, p = false) = true
  def ==(o) = true
end
class SS < String
  def ==(o) = true
end
s = SS.new("q")
r = [U.new, "q"].map do |v|
  case v
  when s then 1
  else 0
  end
end
p r
