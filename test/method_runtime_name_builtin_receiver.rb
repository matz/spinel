# A Method taken by a run-time name from an Array, a String, a Hash or an
# Integer answers the builtin's own method, as a boxed receiver's does: its
# arity, parameters and call, and NameError for a name the class lacks.
a = [3, 1, 2]
m = [:first, :min][ARGV.size]
p a.method(m).parameters
p a.method(m).arity
p a.method(m).call
s = "ab"
n = [:size, :upcase][ARGV.size]
p s.method(n).parameters
p s.method(n).call
h = { a: 1 }
k = [:keys, :size][ARGV.size]
p h.method(k).call, h.method(k).arity
i = 5
j = [:succ, :abs][ARGV.size]
p i.method(j).call
bad = [:nope, :min][ARGV.size]
begin
  a.method(bad)
rescue NameError => e
  p e.class
end
eqm = a.method(:==)
p eqm.arity, eqm.parameters
p a == 3, a != 3, a == "x", a == :s, a == 1.5
