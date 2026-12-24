def foo = :top
class B; def method_missing(n,*a) = [:mm, n]; end
p((B.new.foo rescue :nme))
class B2; def method_missing(n,*a) = [:mm, n]; end
class Object; private def bar = :o; end
p B2.new.bar
