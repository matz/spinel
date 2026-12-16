# The implicit Object parent supplies the missing setter.
class Object
  def method_missing(name, *args)
    p name, args.first
    name == :count ? 4 : :ignored
  end
end

class ImplicitParent
  attr_reader :x
end

a = ImplicitParent.new
p(a.x &&= raise("unreachable"))
p(a.x ||= 1)
p a.x

# Both halves are missing. The assignment answers the computed value.
p(a.count += 2)

class Stopped < ImplicitParent
  undef_method :method_missing
end

begin
  Stopped.new.x ||= 3
rescue NoMethodError
  p :stopped
end
