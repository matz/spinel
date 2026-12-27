# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module A; end
module B; end
class Array; def +(o) = o; end
class K
  ([A] + [B]).each { |m| include m }
end
p K.include?(A)
