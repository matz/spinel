# An object whose own to_s answers a String that holds a NUL is written whole by display and print.
class Label
  def initialize(s) = @s = s
  def to_s = @s
end
s = +"a\0word"
l = Label.new(s)
l.display
puts
[l, 3].each { |x| x.display; print x; puts x }
