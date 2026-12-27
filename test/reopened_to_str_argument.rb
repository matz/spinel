# A String or Array method that takes its argument with to_str runs the
# to_str that stands at the call: a class body that defines it again changes
# the next call's argument, of an object made before it, and of one whose
# class the compiler does not know.
class S
  def to_str = "a"
end
class Z
  def to_str = "z"
end

def take(s)
  buf = +"q"
  buf << s
  ["x" + s, "abc".include?(s), "abc".index(s), "xay".split(s), "banana".delete(s), %w[1 2].join(s),
   "a".start_with?(s), "a" <=> s, "abc".sub("b", s), buf]
end

s = S.new
any = [s, 1].first
p take(s), take(Z.new), "x" + s, "x" + any

class S
  def to_str = "b"
end
p take(s), take(Z.new), "x" + s, "x" + any
