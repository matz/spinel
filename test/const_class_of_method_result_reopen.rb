# A constant assigned the class of a top-level method's result, then
# reopened with `class CONST`: the class header asks the value's type
# while the load record is still being made, which must not crash the
# compiler.

def id(v) = v
def one = 1

A = id(1).class
class A
end

B = one.class
class B
end

p :ok
p A
p A == Integer
p B == Integer
p id(2) + 1
p one * 3
p id("s").upcase
