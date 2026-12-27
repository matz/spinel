# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module A; end
module B; end
QA = A
class K
  [QA, B].freeze.each { |m| include m }
end
p K.include?(A)
