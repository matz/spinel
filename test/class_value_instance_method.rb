module M; def hi = :m; end
class A; include M; end
class B < A; end
[A, B].each { |k| p k.instance_method(:hi).owner }
