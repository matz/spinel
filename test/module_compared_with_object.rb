# A module has no superclass: it is unrelated to Object and BasicObject.
module M; end
module N
  include M
end
class C
  include N
end

p M < Object, M <= Object, M > Object, M >= Object, M <=> Object
p Object < M, Object <= M, Object > M, Object >= M, Object <=> M
p M <= BasicObject, M <= Kernel, Comparable <= Object, Kernel <= Object
p M <= M, M < M, N <= M, M >= N, N < Object
p C <= M, C <= Object, C < BasicObject, Object >= C, C <= N

pair = [M, C]
pair.each { |x| p x <= Object, x < Object, x <=> Object, Object >= x }
