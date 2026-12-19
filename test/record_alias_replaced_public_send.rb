module Kernel
  def public_send(name, arg)
    super(name, arg)
  end
end
S = Struct.new(:x)
class << S
  alias saved []
end
begin
  S.public_send(:private_class_method, :saved)
rescue NoMethodError => e
  p e.name, e.message, e.args, e.receiver.equal?(S)
end
begin
  p S.saved(1).x
rescue NoMethodError => e
  p e.name
end
