class Module
  def private_class_method(name = :saved, ...)
    super
  end
end
S = Struct.new(:x)
class << S
  alias saved []
end
begin
  S.private_class_method(:saved)
rescue NoMethodError => e
  p e.name, e.message, e.args, e.receiver.equal?(S)
end
p S.saved(1).x
