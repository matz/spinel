module Shadow
  def private_class_method(*) = :noop
end
class Module
  include Shadow
end
R = Struct.new(:x)
class << R
  alias saved []
end
class R
  private_class_method :saved
end
begin
  p R.saved(1).x
rescue NoMethodError => e
  p e.name
end
