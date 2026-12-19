S = Struct.new(:x)
class << S
  alias saved []
  protected :saved
end
class S
  p S.saved(1).x
end
class << S
  public :saved
end
p S.saved(2).x
