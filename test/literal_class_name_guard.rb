# A guard comparing a literal's class name with a String is decided at
# compile time, so a def under it counts for respond_to? (msgpack's
# core_ext.rb reopens Integer this way).
module Packs
  def packed = "int"
end

if 1.class.name == "Integer"
  class Integer
    include Packs

    private

    def secret_pack = 1
  end
else
  class Fixnum
    def old_pack = 1
  end
end

class Float
  def half = self / 2 if 1.5.class.name == "Float"
end

class String
  def shout = upcase if "".class.name == "String"
end

class Symbol
  def twice = [self, self] if :a.class.name == "Symbol"
end

class Array
  def second = self[1] if [].class.name == "Array"
end

class Hash
  def width = size if {}.class.name == "Hash"
end

class NilClass
  def blank = true if nil.class.name == "NilClass"
end

class TrueClass
  def yes = "yes" if true.class.name == "TrueClass"
  def no = "no" if false.class.name == "TrueClass"
end

# a `name` of the program's own classes and modules is not Integer's
class Person
  attr_reader :name
end

module Titled
  def self.name = "Titled"
end

def ask(object, name) = object.respond_to?(name)

p ask(1, :packed), ask(1, :secret_pack), ask(1, :old_pack)
p ask(2.0, :half), ask("s", :shout), ask(:s, :twice), ask([], :second), ask({}, :width), ask(nil, :blank)
p ask(true, :yes), ask(true, :no)
p 7.packed, 3.0.half, "hi".shout, :x.twice, [1, 2].second, nil.blank
p defined?(Fixnum)
