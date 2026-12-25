# A send of a visibility word the run gives answers the method's name, as the word does
class Module
  def vis(m) = private_method_defined?(m) ? :private : :public
  def app(m)
    v = vis(m)
    x = send(v, m)
    p x
  end
  def app2(m)
    v = vis(m)
    p(send(v, m))
    [send(v, m), 1].size
  end
  def app3(m)
    v = vis(m)
    send(v, m).then { |z| p z }
  end
end
class K1
  def hi = "hi"
  app :hi
  app2 :hi
  app3 :hi
  private def yo = 1
  app :yo
end
p K1.new.hi
begin; K1.new.yo; rescue NoMethodError => e; puts e.message; end
class Module
  def visibility_of(method)
    private_method_defined?(method) ? :private : :public
  end
  def apply_visibility(method)
    visibility = visibility_of(method)
    (send(visibility, method)).tap { }
  end
end
class K
  def hi = "hi"
  apply_visibility :hi
end
p K.new.hi
