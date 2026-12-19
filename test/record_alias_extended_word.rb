module Words; def private_class_method(*n); :noop; end; end
S = Struct.new(:x)
class << S; alias saved []; end
class S
  extend Words
  def self.private_class_method(*n); super; end
  private_class_method :saved
end
p S.saved(1)
