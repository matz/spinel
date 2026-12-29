# A reopened Object#to_s and #inspect, and Exception reopenings whose
# bodies do more than plain defs: a display before the def, and a
# prepended module that answers first.
class Object
  def to_s = "loud"
  def inspect = "LOUD"
end
module M
  def inspect = "M"
end
class E < StandardError; end
class Exception
  puts E.new("before")
  def to_s = "exc"
end
class Exception
  prepend M
  def inspect = "EXC"
end
p E.new("m")
