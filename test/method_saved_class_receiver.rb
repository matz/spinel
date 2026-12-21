# A bare Method call passes its receiving class to the body and its defaults.
class Parent
  def self.value = 42
  def self.reader = method(:value).name
  def self.details(x = self) = [self, x]
  def self.run
    p method(:reader).call
    p method(:details).call
    p method(:details).call(Parent)
  end
end
class Child < Parent
end
Child.run
