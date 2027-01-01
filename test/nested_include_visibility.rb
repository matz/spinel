# A private or protected method of a module that another module includes stays so in the class.
module L1
  private
  def deep = :deep
  attr_reader :hidden_attr
  def over = :l1
  def opened = :opened
  protected
  def prot = :prot
end
module L2
  include L1
end
module L3
  include L2
  def over = [:l3, super]
  public :opened
end
class C
  include L3
  def cmp(o) = o.prot
  def me = [deep, self.deep, hidden_attr]
end
class E
  extend L3
  def self.call_deep = deep
end
class F
  include L3
  public :deep
end
class G
  include L2
  def deep = [:g, super]
end
def t
  p yield
rescue NoMethodError => e
  puts e.message
end
c = C.new
t { c.deep }
t { c.hidden_attr }
t { c.over }
t { c.opened }
t { c.prot }
t { c.cmp(C.new) }
t { c.me }
t { E.deep }
t { E.call_deep }
t { F.new.deep }
t { G.new.deep }
p C.private_method_defined?(:deep), C.private_method_defined?(:over), C.public_method_defined?(:opened)
p C.private_instance_methods.include?(:deep), C.instance_methods.include?(:deep), C.protected_instance_methods.include?(:prot)
p [c, 1].map { |x| x.respond_to?(:deep) }
x = [c, F.new].each { |o| t { o.deep } }
p x.size

# one module in another, with each way to ask
module Inner
  def pub_i = :pub
  private def one_i = :one
  protected def two_i = :two
end
module Outer
  include Inner
  def call_i = [one_i, two_i]
end
class H
  include Outer
end
class I < H
end
h = H.new
t { h.pub_i }
t { h.call_i }
t { h.one_i }
t { h.two_i }
t { I.new.one_i }
t { h.send(:one_i) }
t { h.public_send(:one_i) }
p h.respond_to?(:one_i), h.respond_to?(:one_i, true)
p H.method_defined?(:one_i), H.private_method_defined?(:one_i), H.protected_method_defined?(:two_i)

# the module included last comes first, and the reader it declares is public by default
module HidesAttr
  private
  attr_reader :which
end
module TakesHidden
  include HidesAttr
end
module ShowsAttr
  attr_reader :which
end
class ShownLast
  include TakesHidden
  include ShowsAttr
end
class HiddenLast
  include ShowsAttr
  include TakesHidden
end
module ShowsAgain
  include HidesAttr
  attr_reader :which
end
class Again
  include ShowsAgain
end
[ShownLast, HiddenLast, Again].each { |k| p [k.public_method_defined?(:which), k.private_method_defined?(:which)] }
p ShownLast.new.which
