# spinel: reject-unsupported: Object#define_singleton_method is not supported by AOT compilation
# ... in a block that a sent instance_eval, or a class method of the program, runs on a class: self there is no object.
class K
  def self.configure(&block) = instance_eval(&block)
end
Other = K
class A
  def by_send = K.send(:instance_eval) { define_singleton_method(:q) { 7 } }
  def by_method = K.configure { define_singleton_method(:r) { 8 } }
  def by_other_name = Other.configure { define_singleton_method(:s) { 9 } }
end
A.new.by_send
A.new.by_method
A.new.by_other_name
p K.respond_to?(:q), K.respond_to?(:r), K.respond_to?(:s)
