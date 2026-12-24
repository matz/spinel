class Object; def omm = :omm; end
module Kernel; def kmm = :kmm; end
class Foo; def method_missing(n, *a) = [:missing, n]; end
p Foo.new.omm
p Foo.new.kmm
