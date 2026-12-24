class A; def foo = "A"; end
class B; def foo = "B"; end
a = [A.new]; a[0, 1] = [B.new]; puts a[0].foo
