S = Struct.new(:x)
class S
  def self.private_class_method(name)
    super
  end
end
class << S
  alias saved []
end
begin
  S.private_class_method(:saved)
rescue NoMethodError => e
  p e.name
end
begin
  p S.saved(1).x
rescue NoMethodError => e
  p e.name
end
