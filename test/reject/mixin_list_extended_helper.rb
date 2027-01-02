# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module Installer
  def install(target, name = :prepend)
    target.send(name, *[self])
  end
end
module Override
  def each = self
  extend Installer
end
Override.class_exec(Array) { |target| install(target) }
module A; end
class Host
  M = [A].freeze
  M.each { |m| include m }
end
p Host.include?(A)
