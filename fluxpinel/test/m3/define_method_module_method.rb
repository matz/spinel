# a Method of Module goes to a singleton class
class Module
  def shout(x) = p([self, x])
end
class S
  class << self
    define_method(:shout, ::Module.method(:shout))
  end
end
S.shout(1)
