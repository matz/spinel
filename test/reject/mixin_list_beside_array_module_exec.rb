# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module Override; end
Override.module_exec(:each) { |name| define_method(name) { } }
Array.prepend Override
module A; end
class Host
  M = [A].freeze
  M.each { |m| include m }
end
