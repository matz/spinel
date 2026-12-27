# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module H1; end
module H2; end
n = "included"
H1.define_singleton_method(n) { |b| p b.include?(H2) }
class K
  M = [H1, H2].freeze
  M.each { |m| include m }
end
