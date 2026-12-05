# A class method a parent hides with private_class_method, which a subclass's
# method-body `extend` covers with a public one once that method runs: the
# subclass's respond_to? and its call read the extend's class-side link cell,
# and where the extend has not run the inherited method stays private, as the
# parent's word set it.
module Greeter
  def hi = :ext
end
class P
  def self.hi = :p
  private_class_method :hi
end
class C < P
  def self.arm
    extend Greeter
    nil
  end
end
class Q < P
  def self.arm
    extend Greeter
    nil
  end
end

p [C.respond_to?(:hi), (C.hi rescue $!.class), C.respond_to?(:hi, true), C.send(:hi)]
C.arm
p [C.respond_to?(:hi), C.hi, P.respond_to?(:hi), (P.hi rescue $!.class)]
p [Q.respond_to?(:hi), (Q.hi rescue $!.class), Q.respond_to?(:hi, true)]
Q.arm if ARGV.size > 5
p [Q.respond_to?(:hi), (Q.hi rescue $!.class)]
