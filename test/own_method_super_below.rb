# `super` in a program's own `method` binds the methods of the receiver's
# class, also those a class below the one that writes it defines.
class Route
  def method(name)
    r = super
    p [:cap, name, r.owner]
    r
  end
  def hi(x) = x + 1
  def lit = method(:ho)
end
class Sub < Route
  def ho(x) = x + 2
  def hi(x) = super * 10
end
class Sub2 < Sub
  def ho(x) = x + 20
end
class Other < Route
  def method(n) = [:other, super]
end
[Sub, Sub2].each { |k| p k.new.method(:hi).call(3), k.new.method(:ho).call(3), k.new.lit.arity }
n = ["ho", "hi"][ARGV.size].to_sym
p Sub.new.method(n).call(3)
p Route.new.method(:hi).unbind.bind(Sub.new).call(1)
begin
  Route.new.method(:ho)
rescue NameError => e
  puts e.message
end
p Other.new.method(:hi)[1].call(1)
