class A; def foo = "A"; end
class B; def foo = "B"; end
a = []
a.concat([B.new])
[A.new, a[0]].each { |v| puts v.foo }
