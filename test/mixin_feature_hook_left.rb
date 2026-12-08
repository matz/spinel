# Shapes whose feature hook is not run at the mixin still build: two modules in one include,
# a class made by Class.new, and a hook that runs a block of defs on its parameter.

module M1
  def self.append_features(base)
    super
  end
  def a = :a
end
module M2
  def self.append_features(base)
    super
  end
  def b = :b
end
class A
  include M1, M2
end
K = Class.new do
  include M1
end
p A.new.a, A.new.b, K.new.a

module M3
  def self.append_features(base)
    super
    base.class_eval do
      def from_block = :from_block
    end
  end
  def c = :c
end
class B
  include M3
end
p B.include?(M3), B.new.c
