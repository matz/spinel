# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module H2; def h2 = 2; end
module D; def self.included(b) = p(b.method_defined?(:h2)); end
module H1; def self.included(b) = b.include(D); end
class K
  M = [H1, H2].freeze
  M.each { |m| include m }
end
