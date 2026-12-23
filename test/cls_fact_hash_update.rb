class A; def foo = "A"; end
class B; def foo = "B"; end
h = {}
h.update(k: B.new)
[A.new, h[:k]].each { |v| puts v.foo }
d = Hash.new(B.new)
[A.new, d[:x]].each { |v| puts v.foo }
