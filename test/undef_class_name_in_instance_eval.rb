# self.class in a class method is Class, but in a block an instance runs it is
# the instance's class, whose undef_method of `name` holds.
class Leaf
  class << self
    undef_method :name
  end
  def self.own = self.class.name
  def self.evaled = new.instance_eval { self.class.name }
  def self.execed = new.instance_exec(1) { |_| self.class.name }
end
p Leaf.own
begin
  p Leaf.evaled
rescue NoMethodError => e
  p e.message, e.receiver
end
begin
  p Leaf.execed
rescue NoMethodError => e
  p e.message, e.receiver
end
