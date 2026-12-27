# A class-body macro whose block removes the class variable the macro set, one
# run through an alias of the class above, and one that gives its text's path
# with no line.
class Module
  def counter(*syms, default: nil)
    syms.each do |sym|
      class_eval("def #{sym}; @@#{sym}; end")
      class_variable_set("@@#{sym}", 1)
      value = (block_given? && default.nil?) ? yield : default
      class_variable_set("@@#{sym}", value) unless value.nil? && class_variable_defined?("@@#{sym}")
    end
  end

  def line_reader(*syms)
    place = caller_locations(1, 1).first
    syms.each { |sym| class_eval("def #{sym} = __LINE__", place.path) }
  end

  def placed_reader(*syms)
    place = caller_locations(1, 1).first
    syms.each { |sym| class_eval("def #{sym} = __LINE__", place.path, place.lineno) }
  end
end

class Removed
  counter(:gone) { remove_class_variable(:@@gone); nil }
  counter(:kept) { nil }
  counter(:given) { 4 }
end
r = Removed.new
p r.gone, r.kept, r.given

class Base
  def self.make(*names) = names.each { |n| class_eval("def #{n} = :base") }
  def make(*names) = names
end
class Sub < Base
  def self.make(*names) = names.each { |n| class_eval("def #{n} = :sub") }
end
class Base
  class << self
    alias first_make make
    alias base_make first_make
  end
  def self.make(*names) = names.each { |n| class_eval("def #{n} = :later") }
end
class Sub
  base_make :a
  make :b
end
class Other < Base
  base_make :a
  make :b
end
p Sub.new.a, Sub.new.b, Other.new.a, Other.new.b

module Maker
  def self.build(*names) = names.each { |n| class_eval("def #{n} = :own") }
  def build(*names) = names.each { |n| class_eval("def #{n} = :maker") }
  alias old_build build
end
class Parent
  extend Maker
end
class Child < Parent
  def self.build(*names) = names.each { |n| class_eval("def #{n} = :child") }
  old_build :a
  build :b
end
p Child.new.a, Child.new.b

class Lines
  line_reader :one, :other
  placed_reader :here
end
p Lines.new.one, Lines.new.other, Lines.new.here

class Sent
  counter(:sent) { send(:remove_class_variable, :@@sent); nil }
end
p Sent.new.sent
