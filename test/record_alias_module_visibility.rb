S = Struct.new(:x)
class << S; alias saved []; end
class Module
  def private_class_method(*args) = :noop
end
class S
  private_class_method :saved
end
p S.saved(1).x
