# A lookup can have no possible body. It still runs before the object.
class Parent
  def paint = :old
  remove_method :paint
  def render = :gone
  undef_method :render
end
class Child < Parent
end

def argument
  puts "evaluated"
end

k = ARGV.empty? ? Child : Parent
begin
  k.instance_method(:render).bind_call(argument)
rescue NameError => e
  p e.name, e.receiver
end

begin
  k.instance_method(:paint).bind_call()
rescue NameError => e
  p e.name, e.receiver
end

begin
  (puts "lookup"; k).instance_method(:map).bind_call(argument)
rescue NameError => e
  p e.name, e.receiver
end
class Parent
  include Enumerable
end
