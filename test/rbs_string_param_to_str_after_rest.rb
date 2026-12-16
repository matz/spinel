# An object passed to a String parameter that follows a rest converts
# through its #to_str.
class TS
  def to_str = "ts"
end

#: (*Integer, String) -> String
def join(*a, s) = "<" + s + ">"

puts join(TS.new)
puts join(1, 2, TS.new)
