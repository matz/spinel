# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module D1; end
class K
  M = [D1]
  M << Comparable
  M.each { |m| include m }
end
p K.include?(Comparable)
