# The implicit Object parent supplies the missing setter.
class Object
  def method_missing(name, *args)
    p name, args.first
    :ignored
  end
end

class ImplicitParent
  attr_reader :x
end

a = ImplicitParent.new
p(a.x &&= 2)
p(a.x ||= 1)
p a.x
