# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module D1; def self.included(b) = p(b.method_defined?(:d2)); end
module D2; def d2 = 2; end
class K
  M = [D1, D2].freeze
  M.each { |m| include m }
end
