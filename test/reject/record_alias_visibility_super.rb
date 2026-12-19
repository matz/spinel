# spinel: reject-unsupported: super into a builtin class-method visibility operation is not supported
# The override runs code before forwarding. Module would change both
# methods' visibility, so reporting a missing superclass method is wrong.
S = Struct.new(:x)
class << S
  alias saved []
  alias other []
  def private_class_method(*names)
    p :override
    super
  end
end
S.private_class_method(:saved, :other)
p S.respond_to?(:saved), S.respond_to?(:other)
