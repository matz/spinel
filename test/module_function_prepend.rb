# A prepended module's module functions are instance methods of it, too:
# private ones, or as a later word says, in front of the class's own.
module Pre
  def pub(x) = "pre:#{x}"
  def pri(x) = "prepri:#{x}"
  def sup(x) = "pre>" + super
  module_function :pub, :pri, :sup
  public :pub, :sup
end
class Base
  prepend Pre
  def pub(x) = "own:#{x}"
  def pri(x) = "ownpri:#{x}"
  def sup(x) = "own:#{x}"
  def go(x) = [pub(x), pri(x), sup(x)]
end
class Sub < Base
  def pub(x) = "sub>" + super
end
rescue_name = ->(o, m) { begin; o.public_send(m, 1); rescue NoMethodError => e; e.class; end }
p Base.new.pub(1), Base.new.go(2), Sub.new.pub(3), Sub.new.go(4)
p Base.new.respond_to?(:pub), Base.new.respond_to?(:pri), Base.private_method_defined?(:pri), Base.method_defined?(:pub)
p Base.instance_method(:pub).owner, Base.instance_method(:pri).owner
p Pre.pub(5), Pre.pri(6)
p rescue_name.(Base.new, :pri), rescue_name.(Sub.new, :pri)

# no method of the name behind it
class Bare
  prepend Pre
  def go = pri(7)
end
p Bare.new.pub(8), Bare.new.go, Bare.new.respond_to?(:pri)

# two classes prepend the module
class Other
  prepend Pre
  def pub(x) = "other:#{x}"
end
p Other.new.pub(9)

# module_function as a section
module Section
  module_function
  def val = helper + 1
  def helper = 10
end
class Uses
  prepend Section
  def val = 0
  def show = val
end
p Uses.new.show, Section.val

# prepended by a reopening
class Late
  def pub(x) = "late:#{x}"
end
p Late.new.pub(1)
class Late; prepend Pre; end
p Late.new.pub(2)
