# An object passed to a String parameter that follows an optional one
# converts through its #to_str.
class TS
  def to_str = "ts"
end

#: (?Integer, String) -> String
def f(a = 1, b) = a.to_s + ":" + b

puts f(TS.new)
