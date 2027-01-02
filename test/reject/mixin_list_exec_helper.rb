# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module Override
  def each = self
  def self.install(target)
    target.prepend(self)
  end
end
Override.class_exec(Array) { |target| install(target) }
module A; end
class Host
  M = [A].freeze
  M.each { |m| include m }
end
p Host.include?(A)
