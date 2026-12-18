# An include or extend in a block given to a call that does not run the
# class method of its name: the block is stored, and the class is unchanged
module Greet
  def greet = :greet
  def self.included(base) = puts("included in #{base}")
  def self.extended(base) = puts("extended #{base}")
end

# a call that reaches method_missing, beside another class's method
class Yielder
  def run = yield
end
class Missing
  def self.method_missing(name, *args, &blk) = (@stored = blk)
  run { include Greet }
  run { extend Greet }
end
p((Missing.new.greet rescue :none))
p((Missing.greet rescue :none))

# a private class method called on its constant
class Hidden
  def self.run = yield
  private_class_method :run
  def self.method_missing(name, *args, &blk) = (@stored = blk)
end
class ByHidden
  Hidden.run { include Greet }
  Hidden.run { extend Greet }
end
p((ByHidden.new.greet rescue :none))
p((ByHidden.greet rescue :none))
