# class_variable_get on self in a class method reads the class it is called on, below which a method_missing differs
class A
  def self.read = class_variable_get(:@@value)
end
class B < A
  @@value = 42
  def self.method_missing(*) = :missing
end
p B.read
