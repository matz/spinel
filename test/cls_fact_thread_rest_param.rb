class A; def foo = "A"; end
class B; def foo = "B"; end
x = nil
Thread.new(B.new) { |*q| x = q[0] }.join
[A.new, x].each { |v| puts v.foo }
