class BasicObject
  def __send__(name, arg)
    super
  end
end
S = Struct.new(:x)
class << S
  alias saved []
end
begin
  S.__send__(:private_class_method, :saved)
rescue NoMethodError => e
  p e.name, e.message, e.args, e.receiver.equal?(S)
end
begin
  p S.saved(1).x
rescue NoMethodError => e
  p e.name
end
