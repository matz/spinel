# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module O; def +(o) = []; end
Object.const_get(:Array).prepend(O)
module A; end
module B; end
class K
  ([A] + [B]).each { |m| include m }
end
