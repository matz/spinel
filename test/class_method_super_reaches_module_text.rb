# super from a class's or module's own name, to_s or inspect reaches Module's, which answers for the class the
# method runs on (a subclass's, an anonymous one's).
module M
  def self.name = super
  def self.to_s = "<" + super + ">"
  def self.inspect = super + "?"
end
p M.name, M.to_s, M.inspect
p [M].inspect
class C
  def self.name = "C!" + super()
  def self.to_s = super.downcase
  class << self
    def inspect = "#" + super
  end
end
class D < C
end
p C.name, C.to_s, C.inspect
p D.name, D.to_s, D.inspect
k = Class.new(C)
p k.to_s.start_with?("#<class:"), k.inspect.start_with?("##<Class:")
p((k.name rescue $!.class))
class E
  def self.name(x = 1) = super
  def self.to_s(*a) = super(*a)
end
p [(E.name rescue $!.message), E.to_s, (E.to_s(1) rescue $!.message)]
