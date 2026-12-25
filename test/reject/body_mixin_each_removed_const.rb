# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module A; end
M = [A].freeze
Object.send(:remove_const, :A)
module A; end
class K
  M.each { |m| include m }
end
p K.include?(A)
