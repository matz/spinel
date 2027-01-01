# An extended module's `lambda` and `proc` answer the class method's
# receiverless calls, and an instance method's answer the instance's.
module M
  def lambda(&b) = [:ext, b.call]
  def proc(&b) = [:eown, b.call]
end
class E
  extend M
  def self.go = lambda { 3 }
  def self.go2 = proc { 4 }
end
p E.go, E.go2
class I
  def lambda(&b) = [:inst, b.call]
  def proc(&b) = [:iown, b.call]
  def go = lambda { 5 }
  def go2 = proc { 6 }
end
p I.new.go, I.new.go2
