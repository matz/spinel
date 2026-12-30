# A class method named as a method every class has, reached through a variable: the class that defines it
# answers its own, a class beside it with none answers Ruby's.
class Shelf
  LIMIT = 1
  @@made = 2
  def self.hash = "own hash"
  def self.object_id = "own id"
  def self.class = :own_class
  def self.itself = :own_itself
  def self.display = print("own display ")
  def self.frozen? = :own_frozen
  def self.freeze = :own_freeze
  def self.nil? = :own_nil
  def self.ancestors = [:own_ancestors]
  def self.included_modules = [:own_included]
  def self.constants = [:OWN]
  def self.class_variables = [:@@own]
  def self.instance_methods(all = true) = [:own_method, all]
  def self.is_a?(k) = [:own_is_a, k]
  def self.const_get(name, all = true) = "own #{name}"
  def self.eql?(o) = :own_eql
  def self.label = "shelf"
end
class Crate
  LIMIT = 3
  @@made = 4
  def tag = 1
  def self.label = "crate"
end
module Rack
  LIMIT = 5
  def self.label = "rack"
end
class Drawer < Shelf; end

def show(k)
  puts k.label
  p k.hash.class, k.object_id.class, k.class, k.itself
  k.display
  puts
  p k.frozen?, k.freeze, k.nil?, k.ancestors.first, k.included_modules.first
  p k.constants, k.class_variables, k.instance_methods(false)
  p k.is_a?(Class), k.const_get(:LIMIT), k.eql?(Crate)
end
[Shelf, Crate, Rack, Drawer].each { |k| show(k) }

# a value that is a class, an object or a number
def any(v) = [v.itself, v.frozen?, v.nil?, v.class, v.is_a?(Integer)]
p any(Shelf), any(Crate), any(7), any("s".dup), any(nil)

# the answers' types differ in one variable
r = Shelf.hash
[Crate, Shelf].each { |k| r = k.hash }
p r

# in a class method the self is any class below
class Shelf
  def self.about = [itself, frozen?, self.class, self.nil?]
end
p Shelf.about, Drawer.about

# a private one refuses, beside a class that displays itself
class Chest
  class << self
    private def display = 1
  end
end
def put(k) = k.display
[Chest, Crate].each do |k|
  put(k)
  puts
rescue NoMethodError => e
  puts e.message
end

# a class that extends a module's `methods`
module Listed
  def methods = [:from_listed]
end
class Desk; extend Listed; end
def names(k) = k.methods
p names(Desk)
