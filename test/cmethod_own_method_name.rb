# A class method that defines its own `method` is what a bare method(...)
# in a class method of the class or a subclass calls.
class Own
  def self.method(n) = "own #{n}"
  def self.show = method(:tag)
end
class Sub < Own
  def self.again = method(:x)
end
class Plain
  def self.tag = 5
  def self.show = method(:tag).call
end
p Own.show, Sub.again, Plain.show
