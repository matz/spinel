# A String subclass value as a `when` value, where the subject may be an
# object with its own to_str: String#=== then asks that object's ==.
class SS < String
  def ==(o) = true
end
class TS
  def to_str = "q"
  def ==(o) = (o == "q")
end
t = SS.new("q")
[TS.new, "q", 3].each { |v| p(case v when t then 1 else 0 end) }
