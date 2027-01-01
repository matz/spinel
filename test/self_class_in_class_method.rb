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
