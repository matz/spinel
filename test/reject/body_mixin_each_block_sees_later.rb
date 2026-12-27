# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module D1; end
module D2; def d2 = 2; end
class K
  [D1, D2].freeze.each do |m|
    p new.respond_to?(:d2)
    include m
  end
end
