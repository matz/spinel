# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module Override
  def each = self
  def self.install(target, name)
    target.send(name, self)
  end
end
Override.install(Array, :prepend)
module A; end
class Host
  M = [A].freeze
  M.each { |m| include m }
end
p Host.include?(A)
