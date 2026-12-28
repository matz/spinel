# A store of a boxed key, or a merge! of a boxed Hash, through a boxed local into a typed Hash built elsewhere
def put(given, k, v)
  held = given
  held[k] = v
  held
end
def fill(given, options)
  held = given
  held.merge!(options)
  held
end
def fill_each(given, options)
  held = given
  options.each { |k, v| held[k] = v } if options
  held[:last] = held.size
  held
end
VALUES = [{ "x" => 1 }, [4, 5], nil, 1]

a = [1, 2]
put(a, VALUES[3], "s")
p a
x = { a: 1 }
put(x, VALUES[1], 2.5)
p x
y = { a: 1 }
p fill(y, VALUES[0]).equal?(y), y
z = { b: 1 }
fill_each(z, VALUES[0])
p z
w = { "s" => "t" }
fill_each(w, VALUES[2])
p w

class Rec
  def merge!(other) = [:rec, other]
end
[Rec.new, { q: 1 }].each { |e| p fill(e, VALUES[0]).class }

n = [{ k: 1 }, "s"][0]
m = n
m.merge!(VALUES[0])
p n
