# Gem::Specification's `def self.include?` is no class this value can be
module Runnable; end
class Base; include Runnable; end
class Plain < Base; end
def add(kind = nil)
  kind ||= Class.new(Base)
  kind.include?(Runnable)
end
p add(Plain), add
Gem.win_platform?
p Gem.name
