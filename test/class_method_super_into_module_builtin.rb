# super from a class method into Module's and Object's own: the receiver's class answers, a subclass too
class K
  ONE = 1
  @@cv = 4
  def foo = 1
  def self.log = (@@log ||= [])
  def self.hash = super
  def self.respond_to?(n, priv = false) = n == :zork || super
  def self.==(o) = o == :same || super
  def self.eql?(o) = super
  def self.frozen? = super
  def self.nil? = super
  def self.itself = super
  def self.freeze
    log << [:freeze, name]
    super
  end
  def self.method_defined?(m, inherit = true)
    log << m
    super
  end
  def self.class_variables = super + [:more]
end
class S < K
  TWO = 2
  def bar = 2
end
[K, S].each do |k|
  p k.hash == k.hash, k.hash == Object.hash, k.respond_to?(:zork), k.respond_to?(:nope), k.respond_to?(:new)
  p k == :same, k == K, k == S, k.eql?(K), k.eql?(S)
end
p K.hash == S.hash, { K => 1, S => 2 }[S]
p K.frozen?, K.nil?, K.itself, S.itself, S.nil?
p K.method_defined?(:foo), K.method_defined?(:bar), S.method_defined?(:foo), S.method_defined?(:bar), S.method_defined?(:foo, false)
p K.class_variables, S.class_variables
S.freeze
p S.frozen?, K.frozen?, K.log
module M
  def self.hash = super
  def self.respond_to?(n, q = false) = super
  def self.frozen? = super
  def self.method_defined?(m) = super
  def self.==(o) = super
  def self.x = 1
  def y = 1
end
p M.hash == M.hash, M.respond_to?(:x), M.respond_to?(:y), M.frozen?, M.method_defined?(:y), M == M, M == K
# (one no subclass calls)
class Lone
  A = 1
  B = 2
  def self.freeze = super
  def self.hash
    h = super
    h.is_a?(Integer) ? :int : h
  end
end
p Lone.hash, Lone.freeze, Lone.frozen?
# a super the program answers keeps its method
class Up
  def self.hash = 5
  def self.nil? = :up
end
class Down < Up
  def self.hash = super + 1
  def self.nil? = [super]
end
p Down.hash, Down.nil?
