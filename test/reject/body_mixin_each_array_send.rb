# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module Override; def each = self; end
Array.send(:include, Override)
module A; end
module B; end
class K
  M = [A, B].freeze
  M.each { |m| include m }
end
