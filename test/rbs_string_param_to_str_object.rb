# An object passed to a String parameter seed converts through its #to_str,
# which no other call names: positional, optional and keyword parameters of a
# top-level method, an instance method and a class method.
class TS
  def initialize(s) = @s = s
  def to_str = "ts:" + @s
end

#: (String) -> String
def wrap(s) = "<" + s + ">"

#: (String, ?String) -> String
def join2(a, b = "-") = a + b

#: (label: String) -> String
def labeled(label:) = "label=" + label

class Box
  #: (String) -> String
  def tag(s) = "[" + s + "]"

  #: (String, String) -> String
  def self.pair(a, b) = a + "|" + b
end

puts wrap(TS.new("a"))
puts wrap("plain")
puts Box.new.tag(TS.new("b"))
puts Box.pair("x", TS.new("c"))
puts join2("y", TS.new("d"))
puts join2("z")
puts labeled(label: TS.new("e"))
