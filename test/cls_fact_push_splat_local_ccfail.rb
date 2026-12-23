class A; def foo = "A"; end
class B; def foo = "B"; end
# shape: a = [A.new]; b = [B.new]; a.push(*b); a.each { |x| puts x.foo }
a = [A.new]; b = [B.new]; a.push(*b); a.each { |x| puts x.foo }
