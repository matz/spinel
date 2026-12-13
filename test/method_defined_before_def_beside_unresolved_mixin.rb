# A method_defined? a class body asks before the def is false, as at that
# point no def has run, though a mixin the record cannot resolve (an include
# of a splat) stands later in the body: that code runs after the ask, so it
# cannot have brought the name by then.
class Host
  p [:before, method_defined?(:splatted), public_method_defined?(:splatted), private_method_defined?(:helper)]
  def splatted = :splatted unless method_defined?(:splatted)
  p [:after, method_defined?(:splatted)]

  private def helper = :helper
  p [:private_after, private_method_defined?(:helper)]

  include(*extra_modules) if respond_to?(:extra_modules)
end
p Host.new.splatted
