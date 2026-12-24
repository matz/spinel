class Foo; end
class Real; def who = "real"; end
module Ext; Foo = Real; end
module Oth; class Foo; def who = "oth"; end; end
w = Ext
puts w::Foo.new.who
