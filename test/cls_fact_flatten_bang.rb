class A; def foo = "A"; end
class B; def foo = "B"; end
# shape: a = [[A.new]]; a.flatten!; a << B.new; a.each { |x| puts x.foo }
a = [[A.new]]; a.flatten!; a << B.new; a.each { |x| puts x.foo }
