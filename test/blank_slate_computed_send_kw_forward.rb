# A computed-name send inside a BasicObject subclass reaches its
# method_missing when that forwards the keywords too.
class Blank < BasicObject
  include ::Kernel
  def initialize(o) = @o = o
  def method_missing(name, *args, **kw, &block) = @o.__send__(name, *args, **kw, &block)
  def via_send(name) = __send__(name)
  def via_public(name) = public_send(name)
end
b = Blank.new("abcd")
::Kernel.p b.via_send(:length)
::Kernel.p b.via_public(:upcase)
