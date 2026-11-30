# A def a visibility word takes in a reopened Kernel (`private def m`) is a
# method of every object, as a bare def there is: a bare call reaches it
# from main and from any class's method, with the word's visibility.
module Kernel
  private def pk = :pk
  protected def kp = :kp
  module_function def mf(x) = x * 2
  private def wrap(&b) = inner(&b)
  private def inner = yield + 1
end

class A
  def a1 = pk
  def a2 = mf(3)
  def a3 = A.new.kp
  def a4 = wrap { 41 }
end

p pk, mf(5), Kernel.mf(6)
a = A.new
p a.a1, a.a2, a.a3, a.a4
p((5.pk rescue $!.class), (5.kp rescue $!.class))
p [1].map { wrap { 2 } }
p Kernel.private_method_defined?(:pk), Kernel.method_defined?(:kp), Kernel.public_method_defined?(:pk)
p Kernel.respond_to?(:pk), Kernel.respond_to?(:pk, true), Object.respond_to?(:kp), 5.respond_to?(:pk, true)
p((Kernel.pk rescue :nm), Kernel.respond_to?(:mf))

# a module function stays the Kernel module's own when a later word changes
# only its instance method's visibility
module Kernel
  module_function def mfp = :mfp
  private :mfp
  module_function
  private def mfq = :mfq
end
p Kernel.mfp, Kernel.mfq, Kernel.respond_to?(:mfp), (5.mfp rescue :nm), mfq

# a later public def of Object's leaves Kernel's own method private
module Kernel
  private def kw_later = :k
end
p Kernel.private_method_defined?(:kw_later)
class Object
  public def kw_later = :o
end
p Kernel.private_method_defined?(:kw_later), Kernel.public_method_defined?(:kw_later)
p Object.public_method_defined?(:kw_later), Object.new.kw_later
