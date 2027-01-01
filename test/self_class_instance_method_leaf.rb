# self.class.instance_method in a class that nothing inherits from
class Base
  def up(a) = [:up, a]
end

module Who
  def who = self.class.instance_method(:run).owner
end

class Leaf < Base
  include Who
  attr_reader :tag

  def initialize(tag) = @tag = tag
  def run(a, b: 1) = [@tag, a, b]
  def init = self.class.instance_method(:initialize).owner
  def call_it = self.class.instance_method(:run).bind(self).call(2, b: 3)
  def call_up = self.class.instance_method(:up).bind_call(self, 4)
  def call_reader = self.class.instance_method(:tag).bind(self).call

  def info
    m = self.class.instance_method(:run)
    [m.name, m.owner, m.arity, m.parameters, m.source_location[1], m.class]
  end
end

l = Leaf.new(1)
p l.init, l.who, l.call_it, l.call_up, l.call_reader, l.info
