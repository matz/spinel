# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
m = :prepend; module O; def +(o) = []; end
Array.send(m, O)
module A; end
module B; end
class K
  M = [A, B].freeze
  M.each { |m| include m }
end
