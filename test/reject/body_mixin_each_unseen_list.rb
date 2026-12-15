# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module D1; end
module Other; DEPS = [D1]; end
class K; DEPS.each { |m| include m }; end
p K.include?(D1)
