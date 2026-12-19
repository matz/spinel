S = Struct.new(:x)
class << S
  alias saved []
end
class S
  def self.private_class_method(a)
    super
  end
  private_class_method :saved
end
begin
  S.saved(1)
rescue NoMethodError => e
  p e.name
end
