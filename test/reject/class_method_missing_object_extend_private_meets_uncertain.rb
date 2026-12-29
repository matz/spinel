class Object
  def x = "obj"
end
module R
  private def x = super
end
module Q
  private def x = super
end
class K
  def self.method_missing(n, *a) = "hook #{n}"
end
class Object
  extend R
  extend Q
end
def f = K.x
module Q
  public def x = super
end
p f
module Q
  private def x = super
end
p((begin; f; rescue NoMethodError; "nme"; end))
