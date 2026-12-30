# is_a?, kind_of? and instance_of? of a class, asked of a class the run gives; equal? with any operand
class K
  def self.a(k) = is_a?(k)
  def self.b(k) = self.kind_of?(k)
  def self.c(k) = instance_of?(k)
  def self.d(k) = K.is_a?(k)
  def self.e(k) = K.instance_of?(k)
  def self.same = [equal?(3), self.equal?(nil), equal?(K), equal?("K"), K.equal?(:K)]
end
module M
  def self.a(k) = is_a?(k)
  def self.c(k) = instance_of?(k)
end
[Class, Module, Integer, Kernel, Object, BasicObject, Comparable, K, M].each do |k|
  p [k, K.a(k), K.b(k), K.c(k), K.d(k), K.e(k), M.a(k), M.c(k)]
end
p K.same
[3, nil, "Class"].each do |k|
  p K.a(k)
rescue TypeError => e
  puts e.message
end
