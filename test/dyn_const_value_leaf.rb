class Foo; end
module Ext; Foo = 5; end
module Oth; class Foo; end; end
w = Ext
puts w::Foo
