# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module D1; def d1 = 1; end
module D2; def d2 = 2; end
DEPS = [D1]
DEPS << D2
class K
  DEPS.each { |d| include(d) }
end
p K.new.d2
