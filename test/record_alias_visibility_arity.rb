S = Struct.new(:x)
class << S; alias saved []; end
class S
  def self.private_class_method; super; end
  begin
    private_class_method :saved
  rescue ArgumentError => e
    p e.class
  end
end
