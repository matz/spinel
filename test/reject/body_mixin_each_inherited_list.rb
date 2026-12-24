# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module A; end
module B; end
class Base; M = [B].freeze; end
M = [A].freeze
module N; end
class N::K < Base; end
module N
  class K
    M.each { |m| include m }
  end
end
p N::K.include?(B)
