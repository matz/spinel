def f(x = 9)
  yield if block_given?
  p x
end
a = [1]
f(*a, &(a.clear; nil))
class Parent
  def f(x = 9)
    p x
  end
end
class Child < Parent
  def f
    a = [1]
    super(*a, &(a.clear; nil))
  end
end
Child.new.f
