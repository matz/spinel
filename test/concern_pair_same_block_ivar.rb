# Two Concern-style modules that each keep the included block in an ivar of
# the same name: each module that extends one of them runs its own block
# where it is included.
module Concern
  def append_features(base) = base.class_eval(&@blk)
  def included(base = nil, &block)
    @blk = block if base.nil?
  end
end
module A
  extend Concern
  included { def x = :x }
end
class U
  include A
end
p U.new.x

module Concern2
  def append_features(base)
    base.class_eval(&@blk)
  end
  def included(base = nil, &block)
    @blk = block if base.nil?
  end
end
module B
  extend Concern2
  included { def y = :y }
end
class V
  include B
end
p V.new.y, V.new.respond_to?(:x), U.new.respond_to?(:y)
