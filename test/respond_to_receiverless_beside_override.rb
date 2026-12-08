# A receiverless respond_to? with a name known only at run time, in a
# program where an unrelated class defines its own respond_to?: in a
# module's method, a class's instance method and a class method.
class Mock
  def respond_to?(sym, include_private = false)
    sym == :x || super
  end
end

module Reader
  def read(attribute)
    send(attribute) if respond_to?(attribute, true)
  end
end

class Topic
  include Reader

  def title = 1
  def check(name) = respond_to?(name)
  def self.able?(name) = respond_to?(name)

  private

  def secret = 2
end

names = [:title, :zork, :secret]
p Topic.new.read(:title)
p Topic.new.read(:zork)
p Topic.new.read(:secret)
p names.map { |n| Topic.new.check(n) }
p Topic.able?(:new), Topic.able?(:zork)
p Mock.new.respond_to?(:x), Mock.new.respond_to?(:title)

# A subclass with its own respond_to? answers through its own method.
class Base
  def dyn(name) = respond_to?(name)
end

class Kid < Base
  def respond_to?(sym, include_private = false)
    sym == :magic || super
  end
end

p Kid.new.dyn(:magic), Kid.new.dyn(:zork)
