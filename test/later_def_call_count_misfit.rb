# A call in a method body that may run before its receiver's class defines
# the method, at a count the def does not take: NoMethodError before the
# def, ArgumentError after it, whether the def is sure to run or runs under
# a condition.
class C; end
def go(o) = o.pair(1)
begin; p go(C.new); rescue => e; p e.class; end
class C; def pair(a, b) = [a, b]; end
begin; p go(C.new); rescue => e; p e.class; end
p C.new.pair(1, 2)

class D; end
def go2(o) = o.duo(1)
begin; p go2(D.new); rescue => e; p e.class; end
if ARGV.empty?
  class D; def duo(a, b) = [a, b]; end
end
begin; p go2(D.new); rescue => e; p e.class; end

# a send at the count, and one at a count the def takes
class E; end
def go3(o, *a) = o.send(:tri, *a)
def go4(o) = o.send(:tri, 1)
begin; p go4(E.new); rescue => e; p e.class; end
class E; def tri(a, b, c) = a + b + c; end
begin; p go4(E.new); rescue => e; p e.class; end
p go3(E.new, 1, 2, 3)
