class Foo; def who = "top"; end
module Ext; class Foo; def who = "ext"; end; end
m = Ext
puts m::Foo.new.who
k = Ext::Foo
puts k.new.who
