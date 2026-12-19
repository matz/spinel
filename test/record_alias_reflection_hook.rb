S = Struct.new(:x)
class << S
  alias saved []
end
class Object
  def respond_to_missing?(name, priv = false)
    p :asked if name == :saved
    name == :saved
  end
end
p S.respond_to?(:saved)
S.private_class_method :saved
p S.respond_to?(:saved)
