S = Struct.new(:x)
class << S
  alias saved []
  alias respond_to? []
end
S.private_class_method :saved
p S.respond_to?(:saved).x
