module M; def mm = :mm; end
class Foo; def method_missing(n, *a) = [:missing, n]; end
include M
p Foo.new.mm
