# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
if ARGV.size > 5
  module D; end
end
class K
  [D].freeze.each { |m| include m }
end
