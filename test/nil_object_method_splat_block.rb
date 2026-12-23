class Object; def w(a = 1, *r, k: 2) = [:obj, a, r, k]; end
class NilClass; def w(a = 10, *r, k: 20) = [:nil, a, r, k]; end
def mk(f) = f ? 7 : nil
arr = [1, 2]
p mk(false).w(*arr)
p mk(false).w { 1 }
