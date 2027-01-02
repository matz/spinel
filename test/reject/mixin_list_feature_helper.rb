# spinel: reject-unsupported: a mixin of a module a block parameter holds, in a class body
module Override
  def each = self
end
module Override
  def self.install(target)
    send(:prepend_features, target)
  end
end
Override.install(Array)
module A; end
class Host
  M = [A].freeze
  M.each { |m| include m }
end
p Host.include?(A)
