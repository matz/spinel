# class_variable_set on a class named by a path gives the variable the value's type, and makes one the class lacks
module Outer
  class Inner
    @@size = 1
    def self.size = @@size
  end
  module Deep; end
end
p Outer::Inner.size
Outer::Inner.class_variable_set(:@@size, "wide")
p Outer::Inner.size, Outer::Inner.class_variable_get(:@@size)
Outer::Inner.class_variable_set(:@@made, [1])
Outer::Deep.class_variable_set(:@@made, 2.5)
p Outer::Inner.class_variable_get(:@@made), Outer::Deep.class_variable_get(:@@made)
p Outer::Inner.class_variables.sort, Outer::Deep.class_variables
