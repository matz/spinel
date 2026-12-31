# A visibility check in a coerce default uses the object being coerced
# as its caller. The check must not exclude the method from dispatch.
class Target
  def self.guard(name) = protected(name)
  def self.hide(name) = private(name)
  def foo = 7
end
class Peer < Target
  def coerce(other, x = Target.new.foo) = [other, x]
end
class Other
  def coerce(other, x: Target.new.foo) = [other, x]
end

def check(obj)
  p 3 + obj
rescue NoMethodError
  puts "denied"
end

check(Peer.new)
check(Other.new)
Target.guard(:foo)
check(Peer.new)
check(Other.new)
Target.hide(:foo)
check(Peer.new)
