# A receiverless respond_to?(name) in a class body, or a class method, is the
# class side's own when the class or a superclass defines def self.respond_to?.
class Base
  def self.respond_to?(n, *) = n == :base_zz ? :base : false
end
class Kid < Base
  NM = :base_zz
  A = respond_to?(NM)
  B = respond_to?(:base_zz)
  C = respond_to?(:new)
  def self.abc = [A, B, C]
  def self.ask(n) = respond_to?(n)
end
class Body
  def self.respond_to?(n, *) = n == :body_zz ? 42 : nil
  NM = :body_zz
  X = respond_to?(NM)
  Y = respond_to?(:body_zz)
  Z = respond_to?(:other)
end
p Kid.abc, Kid.ask(:base_zz), Kid.ask(:new), [Body::X, Body::Y, Body::Z]
