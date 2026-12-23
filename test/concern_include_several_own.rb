# A program's own include or prepend takes its arguments as one call, where a feature hook is defined too.
module Hooked
  def self.append_features(base) = super
  def self.prepend_features(base) = super
end

class Cfg
  def self.include(*patterns)
    @patterns = patterns
    self
  end

  def self.patterns = @patterns

  def self.prepend(first, second) = puts("#{first} #{second}")
end
Cfg.include(String, Integer)
p Cfg.patterns
Cfg.prepend(Array, Hash)

class Query
  def include(*names) = p(names)
  def go = include(String, Integer)
end
Query.new.go

module Extension
  def include(*names) = p(names)
end
class Extended
  extend Extension
  include(Float, Symbol)
end
