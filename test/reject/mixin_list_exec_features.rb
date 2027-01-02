# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module Override; def each = self; end
Override.module_exec(Array) { |target| send(:prepend_features, target) }
module A; end
class Host
  M = [A].freeze
  M.each { |m| include m }
end
p Host.include?(A)
