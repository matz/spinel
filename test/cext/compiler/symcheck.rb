require_relative "symcheck"
%w[abc a_b? a! a= @a @@a $a A + [] []= a-b 1a ?a a? == ! !~ <=> $1 $-w].each do |name|
  p SymCheck.check(name)
end
["", "a b", "é", "a?b", "@", "\xff".b].each do |name|
  p SymCheck.check(name)
end
%w[!@ ~@ []? foo!= foo?= Foo= $0 $01 $~ @1 += -@].each do |name|
  p [name, SymCheck.check(name)]
end
