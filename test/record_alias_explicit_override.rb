S = Struct.new(:x)
class << S
  alias saved []
end
class S
  def self.private_class_method(*) = :noop
  p S.private_class_method :saved
end
p S.saved(1).x
