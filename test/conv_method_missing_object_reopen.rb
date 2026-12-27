# a class whose root is a reopened Object converts through its method_missing
class Object
  def self.x = 1
end
class K
  def method_missing(n, *a) = n == :to_int ? 5 : super
  def respond_to_missing?(n, q = false) = n == :to_int || super
end
p Integer([K.new, 1][0]), K.x
