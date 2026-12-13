# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module D1; end
DEPS = [D1]
D3 = DEPS
D3 << Comparable
class K; DEPS.each { |m| include m }; end
p K.include?(Comparable)
