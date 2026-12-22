# singleton_methods takes at most one argument.
module M; end
class K; end
[Object.new, K, M, Class.new, 1, "s", [], nil, :s].each do |r|
  begin
    r.singleton_methods(1, 2)
    p :no_error
  rescue ArgumentError => e
    p e.message
  end
end
begin
  Object.new.singleton_methods(1, 2, 3) {}
rescue ArgumentError => e
  p e.message
end
p Object.new.singleton_methods(false), K.singleton_methods(true).class

class Own
  def singleton_methods(a, b) = a + b
end
p Own.new.singleton_methods(1, 2)

# a definition that the program gives Module, Class or Object
class K; end
class Module
  def singleton_methods(*a) = [:mod, a]
end
p K.singleton_methods(1, 2), Module.new.singleton_methods(1, 2)
class Class
  def singleton_methods(a, b) = [:cls, a, b]
end
p K.singleton_methods(1, 2), K.send(:singleton_methods, 1, 2)
def K.go = singleton_methods(3, 4)
p K.go
class Object
  def singleton_methods(*a) = [:obj, a]
end
class Body
  p singleton_methods(1, 2)
end
p K.instance_eval { singleton_methods(1, 2) }
p Object.new.singleton_methods(1, 2)
