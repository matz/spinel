module P; X = 1; end
class C; prepend P; end
class E < C; end
p C.const_defined?(:X)
p E.const_defined?(:X)
p C::X
