R = Struct.new(:x)
class << R
  alias saved []
end
class Module
  def private_class_method(*) = super
end
begin
  class R
    private_class_method :saved
  end
rescue NoMethodError => e
  p e.name, e.args, e.receiver.equal?(R)
end
p R.saved(3).x
