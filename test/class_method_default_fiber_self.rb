# A Fiber in the default of a class method's parameter runs with the class the
# call names, which the default's code takes from the call site.
class Base
  def self.label = "label of #{name}"
  def self.tag = "tag of #{name}"
  def self.make(fiber = Fiber.new { name }) = fiber
  def self.from_method(fiber = Fiber.new { method(:tag).call }) = fiber
  def self.keyword(n, fiber: Fiber.new { |x| "#{name} #{n} #{x}" }) = fiber.resume(n + 1)
  def self.stepped(fiber = Fiber.new { Fiber.yield name; label }) = [fiber.resume, fiber.resume]
  def self.again = make.resume
end
class Child < Base
  def self.label = "child label"
end

p Base.make.resume, Child.make.resume
p Base.from_method.resume, Child.from_method.resume
p Base.keyword(1), Child.keyword(2)
p Base.stepped, Child.stepped
p Base.again, Child.again
p Child.make(Fiber.new { :given }).resume
