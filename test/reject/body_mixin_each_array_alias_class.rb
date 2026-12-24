# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
Ar = Array
class Ar; def +(o) = []; end
module A; end
module B; end
class K
  ([A] + [B]).each { |m| include m }
end
