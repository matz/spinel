module Ns; end
Ns::S = Struct.new(:a)
p Ns::S.new(1)
p Ns::S.name
Ns::D = Data.define(:a)
p Ns::D.new(a: 1)
puts Ns::S.new(2).inspect
