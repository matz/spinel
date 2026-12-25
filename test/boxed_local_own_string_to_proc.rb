# A local that holds a Method or a String with a to_proc of the program's own,
# read from a Hash entry, where another Hash holds a Symbol under the key.
class String
  def to_proc = proc { "str:" + self }
end
class R; def nm = "nm"; end
o = [{ k: "a b" }, { k: 1.method(:+) }]
s = [{ k: :nm }]
x = o[0][:k]
p x.to_proc.call, s.size
x = o[1][:k]
p x.to_proc.call(2)
