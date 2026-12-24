class A; def foo = "A"; end
class B; def foo = "B"; end
b = [B.new, A.new]
i = [A.new]
i.push(*b) { }
p i.size
p i.map(&:foo)
