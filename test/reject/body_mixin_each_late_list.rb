# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module D1; end
class K
  M.each { |m| include m }
  M = [D1, ::D1].freeze
end
p K.include?(D1)
