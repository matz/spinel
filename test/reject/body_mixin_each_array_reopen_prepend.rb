# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module Override; def +(o) = []; end
class Array
  prepend Override
end
module A; end
module B; end
class K
  ([A].freeze + [B]).freeze.each { |m| include m }
end
