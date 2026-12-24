# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
class Array; undef +; end
module A; end
module B; end
class K
  ([A] + [B]).each { |m| include m }
end
