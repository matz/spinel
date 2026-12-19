class Object
  def private_class_method(*names)
    p self, names
    :done
  end
end
R = Struct.new(:x)
class << R
  alias saved []
end
class R
  private_class_method :saved
end
begin
  R.saved(3)
rescue NoMethodError => e
  p e.name
end
class Module
  def private_class_method(*) = super
end
class R
  public_class_method :saved
  p private_class_method(:saved)
end
p R.saved(4).x
