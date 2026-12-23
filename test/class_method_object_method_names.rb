# A class method the program defines under the name of a method every
# object or class answers (display, frozen?, nil?, freeze, singleton_class,
# singleton_class?) is the one a call on the class runs, as in Ruby: its
# own value, not the builtin's.
module Shown
  def self.display = "shown"
  def self.frozen? = "never"
  def self.nil? = "no"
  def self.freeze = "kept"
  def self.singleton_class = "own"
  def self.singleton_class? = "nope"
end
p Shown.display, Shown.frozen?, Shown.nil?, Shown.freeze, Shown.singleton_class, Shown.singleton_class?

class Base
  def self.display = "base display"
  def self.frozen? = :maybe
end
class Derived < Base; end
p Derived.display, Derived.frozen?

module Made; end
Made.define_singleton_method(:display) { "made" }
Made.define_singleton_method(:nil?) { :made }
p Made.display, Made.nil?

# a class with no method of its own still answers the builtin's
module Plain; end
p Plain.frozen?, Plain.nil?, Plain.singleton_class?
p Plain.singleton_class

# self in the class body reaches the class's own freeze, dup and clone too
class Seal
  def self.freeze = "sealed"
  def self.dup = "duped"
  def self.clone = "cloned"
  p self.freeze, self.dup, self.clone
  p freeze
end
