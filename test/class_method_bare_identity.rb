# A receiverless object_id, __id__, hash, nil?, is_a?, kind_of?,
# instance_of?, equal?, eql? or singleton_class? in a class method is
# a call on the class (thread_mattr_reader and class_attribute shape)
class Box
  attr_reader :v
  def initialize(v) = @v = v
end
class K
  def self.key = "attr_#{object_id}"
  def self.ids = [object_id == __id__, object_id == self.object_id, hash == self.hash]
  def self.preds = [nil?, is_a?(Class), kind_of?(Module), instance_of?(Class), equal?(K), eql?(K), singleton_class?]
  def self.in_map = [1, 2].map { object_id == self.object_id }
  def self.in_ie(o) = o.instance_eval { is_a?(Box) }
  def self.eq(o) = equal?(o)
  def self.hash = 42
  def self.h2 = hash
end
class S < K
end
class T
  def self.ok? = nil?
  def self.nil? = :own
end
p K.key == K.key, K.key == S.key, K.key == "attr_#{K.object_id}"
p K.ids, S.ids, K.preds, S.preds
p K.in_map, K.in_ie(Box.new(1)), K.eq(K), S.eq(K)
p K.h2, S.h2, T.ok?
class Klass
  def self.key = "attr_#{object_id}"
  def self.sc? = singleton_class?
end
p Klass.key == Klass.key, Klass.key == K.key, Klass.sc?
