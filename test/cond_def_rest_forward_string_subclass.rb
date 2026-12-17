# A def with a rest parameter under a run-time condition in a String
# subclass, forwarding a splat to a String builtin that takes any count
# (squeeze, delete, count): each count reaches it.
class Buf < String
  def squeeze(*args) = to_str.squeeze(*args) if ARGV.size < 100
  def delete(*args) = "d:" + to_str.delete(*args) if ARGV.size < 100
end
b = Buf.new("foo  bar")
p b.squeeze("o")
p b.squeeze
p b.squeeze("o", "a-z")
p b.delete("o")
p b.delete("a-z", "^b")
a = ["o"]
p b.squeeze(*a)
