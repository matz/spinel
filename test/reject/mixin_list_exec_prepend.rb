# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module Override; def each = self; end
Override.class_exec(Array) { |target| target.prepend(self) }
module A; end
class Host
  M = [A].freeze
  M.each { |m| include m }
end
p Host.include?(A)
