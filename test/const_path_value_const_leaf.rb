class Foo; end
module Ext; class Foo; end; end
module Val; Foo = 5; end
m = Val
r = begin
  m::Foo
rescue NameError
  :rescued
end
p r
p [Val].map { |q| q::Foo }
