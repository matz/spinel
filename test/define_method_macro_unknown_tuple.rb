# A block that takes an element apart, where the element is an argument whose
# value is not known when the macro is expanded: it may be an Array.
def tuple = [1, 2]

class Base
  def self.parts(*values)
    values.each { |a, b| define_method(:part) { b } }
  end
end

class First < Base
  parts tuple
end

class Second < Base
  parts [3, 4]
end

p First.new.part, Second.new.part
