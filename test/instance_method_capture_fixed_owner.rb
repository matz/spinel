class Parent
  def f = :parent
  def g = :same
end
class Child < Parent
  private :f
  public :g
end
class Grandchild < Child
end
[Child, Grandchild, Parent].each do |klass|
  saved = klass.instance_method(:f)
  p saved.owner, klass.instance_method(:g).owner
  begin
    p saved.bind(Parent.new).call
  rescue TypeError
    p :blocked
  end
  p saved.bind_call(Parent.new)
end
