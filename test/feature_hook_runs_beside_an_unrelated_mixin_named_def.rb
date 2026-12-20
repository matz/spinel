# A module's append_features, extend_object and prepend_features run for a
# mixin in a class body when a def of the mixin's name stands in an
# unrelated class, which the class body's self does not reach.
module Own
  def self.append_features(base)
    puts "own #{base}"
  end
end
module Sup
  def self.append_features(base)
    puts "sup #{base}"
    super
  end
  def hi = "hi from Sup"
end
module Ext
  def self.extend_object(obj)
    puts "ext #{obj}"
  end
end
module Pre
  def self.prepend_features(base)
    puts "pre #{base}"
    super
  end
  def hi = "pre #{super}"
end
class Target
  include Own
  include Sup
  extend Ext
  prepend Pre
end
p Target.ancestors.take(4)
p Target.new.hi
class Other
  def include(m) = "other include #{m}"
  def extend(m) = "other extend #{m}"
  def prepend(m) = "other prepend #{m}"
end
p Other.new.include(1)
p Other.new.extend(2)
p Other.new.prepend(3)
