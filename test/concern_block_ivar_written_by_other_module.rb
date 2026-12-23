# A Concern-style hook runs the block a module keeps in @blk as the
# including class's body. A singleton method of another module that writes
# an ivar of the same name writes its own module's, never the mixin's: the
# hook still finds the block. One of the mixin's own singleton methods does
# change the block.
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

module B
  extend Concern
  included { def x = :x }
  def self.zap = @blk = proc { def y = :y }
end
B.zap
class V
  include B
end
p V.new.respond_to?(:x)
p V.new.y

module Quiet
  def self.append_features(base) = @blk = @blk.itself
end
module Other
  def self.reset = @blk = nil
end
