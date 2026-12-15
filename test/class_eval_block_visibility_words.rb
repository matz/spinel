# A visibility word in a class_eval block sets the visibility of the
# methods after it, as in a class body, and only inside that block.
class A
  def call_helper = helper
end
A.class_eval do
  private

  def helper = "h"
end
p A.new.send(:helper)
p A.private_method_defined?(:helper)
p A.new.call_helper
begin
  A.new.helper
rescue NoMethodError => e
  p e.message
end

class B
  def cmp(o) = o.secret
end
B.class_eval do
  def open1 = 1

  protected

  def secret = 42

  public

  def open2 = 2
end
p B.new.cmp(B.new)
p B.protected_method_defined?(:secret)
p B.public_method_defined?(:open1)
p B.public_method_defined?(:open2)
begin
  B.new.secret
rescue NoMethodError => e
  p e.message
end

class C
end
C.class_exec do
  def a = 1
  def b = 2
  private :a
  private def c = 3
  def d = 4
end
p C.private_method_defined?(:a)
p C.public_method_defined?(:b)
p C.private_method_defined?(:c)
p C.public_method_defined?(:d)
p C.new.send(:a) + C.new.b + C.new.send(:c) + C.new.d

module M
end
M.module_eval do
  private

  def m_helper = "m"
end
class D
  include M
  def use = m_helper
end
p M.private_method_defined?(:m_helper)
p D.new.use

# the word does not reach the body around the block
class E
  A.class_eval do
    private
    def other = 5
  end
  def after = 6
end
p E.public_method_defined?(:after)
p A.private_method_defined?(:other)
p E.new.after

def top_after = 7
p top_after

# in a method's body, and on the body's own class
class G
end
def setup_g
  G.class_eval do
    private
    def gz = 1
    public
    def gy = 2
  end
end
setup_g
p G.private_method_defined?(:gz)
p G.public_method_defined?(:gy)
p G.new.gy

class H
  class_eval do
    private
    def hq = 3
  end
  def hr = hq
end
p H.private_method_defined?(:hq)
p H.new.hr
