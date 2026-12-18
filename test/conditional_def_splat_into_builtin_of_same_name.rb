# A def under a run-time condition that forwards its rest parameter to the
# builtin method of its own name, in a String subclass.
class Buf < String
  def squeeze(*args) = to_str.squeeze(*args) if ARGV.size < 100
end
b = Buf.new("foo  bar")
p b.squeeze("o")
p b.squeeze
p b.squeeze("a-z")
p b.squeeze("o", "o")
class Dub < String
  def tr(*args) = to_str.tr(*args).upcase unless ARGV.size > 100
end
p Dub.new("xxyy").tr("x", "z")
class Tub < String
  def delete(*args) = to_str.delete(*args) if ARGV.size < 100
end
p Tub.new("hello").delete("l")
