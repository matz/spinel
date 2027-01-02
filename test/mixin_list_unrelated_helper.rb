module Walk
  extend self
  def each = self
end
module Other
  def self.install(target)
    target.prepend(self)
  end
end
module A; end
class Host
  M = [A].freeze
  M.each { |m| include m }
end
p Host.include?(A)
