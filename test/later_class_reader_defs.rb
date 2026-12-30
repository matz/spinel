# A class method named as a reader every class has, defined in a later reopening, answers from there on:
# a call made ahead of it, from a method or not, meets the class's own.
class Shape
  LIMIT = 4
  @@made = 2
  def self.area = @@made
  def self.report(k)
    puts "in: #{frozen?} #{k.nil?} #{hash.class} #{constants.inspect}"
  end
end
class Round < Shape; end
module Tools
  UNIT = 1
end

def show(label)
  puts "#{label}: #{Shape.frozen?.inspect} #{Shape.nil?.inspect} #{Shape.itself.inspect} #{Shape.hash.class} #{Shape.object_id.class}"
  puts "  #{Shape.class.inspect} #{Shape.ancestors.first.inspect} #{Shape.constants.inspect} #{Shape.class_variables.inspect}"
  puts "  #{Shape.respond_to?(:area).inspect} #{Shape.is_a?(Class).inspect} #{Shape.instance_of?(Module).inspect}"
  puts "  #{Round.frozen?.inspect} #{Round.constants.inspect} #{Tools.frozen?.inspect} #{Tools.constants.inspect} #{Tools.ancestors.inspect}"
end
def shown
  Shape.display
  puts
end

show("before")
shown
Shape.report(nil)

class Shape
  def self.frozen? = :own_frozen
  def self.nil? = :own_nil
  def self.itself = :own_itself
  def self.hash = "own hash"
  def self.object_id = "own id"
  def self.class = :own_class
  def self.ancestors = [:own_ancestor]
  def self.constants = [:OWN]
  def self.class_variables = [:@@own]
  def self.respond_to?(name, all = false) = :own_respond
  def self.is_a?(k) = [super, k]
  def self.instance_of?(k) = :own_instance
  def self.display = print("own display")
end
module Tools
  def self.frozen? = [super, :tools]
  def self.constants = super + [:MORE]
  def self.ancestors = [:tools]
end

show("after")
shown
Shape.report(1)
