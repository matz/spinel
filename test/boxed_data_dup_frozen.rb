# dup and clone of a Data instance held in a boxed slot (made through a
# class value) stay frozen; a Struct's dup does not.
k = Data.define(:foo)
k = Integer if ARGV.size > 99
t = k.new(foo: 1)
p t.frozen?
p t.dup.frozen?
p t.clone.frozen?
p t.dup == t, t.dup.foo
P = Struct.new(:x)
u = P.new(1)
u = 2 if ARGV.size > 99
p u.dup.frozen?
