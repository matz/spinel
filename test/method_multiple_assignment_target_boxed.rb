# A Method of a builtin's value a multiple assignment took out of a method's values: the
# local holds it boxed, and its capture binds it as any class's.
def pr(v) = [{ "n" => v }, [1, 2], "s", 5]
a, b, s, i = pr(3)
p a.method(:[]).call("n"), b.method(:sum).call, s.method(:upcase).call, i.method(:+).call(1)
x, y = 1, "q"
p x.method(:succ).call, y.method(:size).call
def pack(value)
  { "n" => value }
end
def pair(value)
  return pack(value), 7
end
a, b = pair([1][1])
p a.method(:[]).call("n"), b
