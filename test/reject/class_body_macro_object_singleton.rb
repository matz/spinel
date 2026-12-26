# A class-body macro run through an alias on Object's singleton class, where
# Object has instance methods of the two names as well.
class Object
  def self.build(*names) = names.each { |n| class_eval("def #{n} = :singleton", __FILE__, __LINE__) }
  def build(*names) = names.each { |n| class_eval("def #{n} = :instance", __FILE__, __LINE__) }
  alias macro_build build
  class << self
    alias macro_build build
  end
end

class Example
  macro_build :x
end
p Example.new.x
