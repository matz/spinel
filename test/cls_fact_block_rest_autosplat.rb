class A; def foo = "A"; end
class C; def foo = "C"; end
def y2 = yield([A.new, C.new])
x = nil
y2 { |a, *r| x = r[0] }
[A.new, x].each { |v| puts v.foo }
