S = Struct.new(:a)
class << S
  alias saved []
end
class Module
  def private_class_method(*) = :ignored
end
class S
  p private_class_method :saved
end
p S.saved(5).a
