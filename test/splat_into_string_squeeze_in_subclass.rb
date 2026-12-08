# A String subclass whose squeeze takes a rest parameter and calls
# String#squeeze with the splat on to_str.
class Buf < String
  def squeeze(*args) = to_str.squeeze(*args)
  def squeeze!(*args) = to_str.squeeze!(*args)
end

b = Buf.new("foo  bar")
p b.squeeze, b.squeeze("o"), b.squeeze("o", "a-z"), b.squeeze.class
p b.squeeze!(" "), b
