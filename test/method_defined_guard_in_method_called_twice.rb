class A; end
def go(k) = (k.method_defined?(:m) ? "def" : "abs")
p go(A)
class A; def m = 1; end
p go(A)
def go2 = (A.respond_to?(:zz) || A.new.respond_to?(:m2) ? "def" : "abs")
p go2
class A; def m2 = 1; end
p go2
