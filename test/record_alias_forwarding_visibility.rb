S = Struct.new(:a)
class << S
  alias saved []
end
module Stop
  def private_class_method(*) = :noop
end
module Forward
  def private_class_method(*args) = super
end
class S
  extend Stop
  extend Forward
  private_class_method :saved
end
p S.saved(1).a
