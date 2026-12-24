module Ext; class Foo; end; end
module Val; Foo = 5; end
m = Val
p m::Foo
