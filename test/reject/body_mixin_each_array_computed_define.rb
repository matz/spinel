# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
class Array; define_method([:e, :ach].join) { self }; end
module A; end
module B; end
class K
  M = [A, B].freeze
  M.each { |m| include m }
end
