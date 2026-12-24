class Foo; def go = 1.frozen?; end
module Kernel; def frozen? = :mine; end
p 1.frozen?
p Foo.new.go
