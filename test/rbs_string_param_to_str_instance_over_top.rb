# A bare call in an instance method binds the instance method of its name
# ahead of a top-level method of the same name, and an object passed to its
# String parameter converts through its #to_str.
class TS
  def to_str = "ts"
end

#: (Integer) -> String
def tag(n) = n.to_s

class Box
  #: (String) -> String
  def tag(s) = "[" + s + "]"

  def run = tag(TS.new)
end

puts tag(1)
puts Box.new.run
