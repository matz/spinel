# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module D1; end
module D2; end
class K
  module D1; end
  [D1, D2].each { |m| include m }
end
p K.include?(::D1)
