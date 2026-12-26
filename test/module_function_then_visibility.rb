# A visibility word after module_function sets the instance method's
# visibility: the classes that include the module see it, too.
module Pub
  def f = 1
  module_function :f
  public :f
end
class C; include Pub; end
class D < C; end
p Pub.public_method_defined?(:f), Pub.instance_methods
p C.method_defined?(:f), C.public_method_defined?(:f), C.private_method_defined?(:f)
p D.method_defined?(:f), C.new.respond_to?(:f), D.new.respond_to?(:f)
p C.new.f, D.new.public_send(:f), Pub.f

module Section
  module_function
  def f = 2
  def h = 3
  public
  def g = 4
  public :f
end
class E; include Section; end
p Section.instance_methods.sort, Section.respond_to?(:f), Section.respond_to?(:g)
p E.method_defined?(:f), E.method_defined?(:h), E.private_method_defined?(:h)
p E.new.respond_to?(:f), E.new.respond_to?(:h), E.new.respond_to?(:g), E.new.f

module Prot
  def f = 5
  module_function :f
  protected :f
  def same(o) = o.f
end
class F; include Prot; end
p Prot.protected_method_defined?(:f), F.protected_method_defined?(:f), F.private_method_defined?(:f)
p F.new.respond_to?(:f), F.new.same(F.new), Prot.f
begin
  F.new.f
rescue NoMethodError => e
  puts e.message.sub(/an instance of /, "")
end

# the word ahead of module_function does not last
module Ahead
  def f = 6
  public :f
  module_function :f
end
class G; include Ahead; end
p G.method_defined?(:f), G.private_method_defined?(:f), G.new.respond_to?(:f), Ahead.f

# the includer's own word wins
class H
  include Pub
  private :f
end
p H.method_defined?(:f), H.private_method_defined?(:f), H.new.respond_to?(:f)

# a class the module extends
class I; extend Pub; end
p I.respond_to?(:f), I.f

# through a module that includes it
module Outer; include Pub; include Section; end
class J; include Outer; end
p J.method_defined?(:f), J.method_defined?(:h), J.private_method_defined?(:h), J.new.respond_to?(:f), J.new.f
module Around; include Pub; end
p Around.instance_methods
