# A writer reached by a forwarder's __send__(name, *args, &blk), where the target may have a method_missing of its own:
# the write takes no block, the method_missing is given it.
class Target
  attr_accessor :slot
end
class Forward
  def initialize(t) = @t = t
  def method_missing(name, *args, &blk) = @t.__send__(name, *args, &blk)
  def respond_to_missing?(name, all = false) = @t.respond_to?(name, all)
end
class Last
  def method_missing(name, *args, &blk) = p([name, args, blk ? blk.call : :no_block])
  def respond_to_missing?(name, all = false) = true
end
d = Forward.new(Target.new)
d.slot = 5
p d.slot
n = Forward.new(Forward.new(Target.new))
n.slot = [6]
p n.slot
p d.respond_to?(:slot=), d.respond_to?(:plain)
m = Forward.new(Forward.new(Last.new))
m.slot = 7
m.public_send(:slot=, 8) { :given }
d.public_send(:slot=, 9) { :unused }
p d.slot
