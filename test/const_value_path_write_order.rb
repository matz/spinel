# The parts of a multiple assignment's targets are read left to right and the stores run in order, with a constant of a value among them.
module M; end
module M2; end
S = Struct.new(:v)
def mod(l, x) = (l << x; M)

l = []; h = {}
h[(l << :k; :k)], mod(l, :a)::A1 = 1, 2
p l, h, M::A1

l = []; s = S.new(0)
(l << :s; s).v, mod(l, :m)::A2, (l << :t; h)[(l << :i; :i)] = 1, 2, 3
p l, s.v, M::A2, h

a = nil
begin
  (l; 3)::B1, a, (l; M)::B2 = 1, 2, 3
rescue TypeError => e
  p e.message, a, M.const_defined?(:B2)
end

ary = [1, 2, 3]; i = 0; m = M
m::C1, i, ary[i], *r = 9, 2, 8, 4, 5
p ary, i, r, M::C1

n = M; m = M2
((n::D1, (n = m; n)::D2 = 1, 2))
p M::D1, M2::D2, n

l = []
*mod(l, :a)::E1, x = 1, 2, 3
p l, M::E1, x

m = M
m::F1, x = m::F2 = 5, 6
p x, M::F1, M::F2
