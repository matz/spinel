# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module D1; def d1 = 1; end
mods = [D1]
class K
  mods.each { |d| include(d) }
end
p K.new.d1
