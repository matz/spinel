# self.class in a class method is Class, which has none of the class's own methods.
class Leaf
  def self.tag = :leaf
  def self.ask = self.class.tag
  def self.kind = self.class
  def self.answers = self.class.respond_to?(:tag)
  def self.evaled = new.instance_eval { self.class.tag }
  def ask = self.class.tag
  def made = self.class.new

  class << self
    def ask_too = self.class.tag
  end
end

def report
  p yield
rescue NoMethodError => e
  p e.message
end

report { Leaf.ask }
report { Leaf.ask_too }
p Leaf.kind, Leaf.answers
p Leaf.evaled, Leaf.new.ask, Leaf.new.made.class

# its new makes a class, a module's a module
class Top
  def self.make = self.class.new
  class << self
    def make_too(flag) = flag ? self.class.new : nil
  end
end
class Below < Top; end
module Kit
  def self.make = self.class.new
end
p Top.make.class, Top.make_too(true).class, Below.make.class, Kit.make.class
p Top.make.name, Top.make.new.is_a?(Top)
