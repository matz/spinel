# a class's own constant is found ahead of a prepended module's, a superclass's in the order of the ancestors
module P; K = :p; ONLY_P = 1; end
module I; K = :i; end
class S; prepend P; K = :s; end
class T < S; end
class U < S; include I; end
class V < S; include I; K = :v; end
class W; prepend P; end
class X < W; K = :x; end
class Y < W; include I; end
module M; prepend P; K = :m; end
class Z; include M; end
class Z2 < Object; prepend P; include P; end
class Q; include P; K = :q; end
class R < Q; prepend P; end
[S, T, U, V, W, X, Y, M, Z, Z2, Q, R].each { |k| p [k, k.const_get("K"), k.const_defined?("ONLY_P"), k.ancestors.take_while { |a| a != Object }] }
