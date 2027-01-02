# A constant may hold an object that answers instance_methods by its method_missing: the splat reaches it as it is
class Proxy
  def method_missing(name, *args) = [name, args]
  def respond_to_missing?(*) = true
end
X = Proxy.new
p X.instance_methods(*[1, 2]), X.public_instance_methods(*[])
none = []
p X.private_instance_methods(*none), X.instance_methods(*[nil, 3])
