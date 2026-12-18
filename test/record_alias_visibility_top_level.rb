def private_class_method(*n) = :noop
S = Struct.new(:x)
class << S
  alias saved []
end
class S
  private_class_method :saved
end
begin
  S.saved(1)
rescue NoMethodError => e
  p e.name
end
