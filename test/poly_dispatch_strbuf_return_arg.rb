# Regression test for #13696: a String built with +"" and << returned by a
# method and passed through a hoisted boxed receiver dispatch.
class Object
  def dyn(name)
    puts "dyn #{name}"
  end
end

class Widget
end

def label(text)
  out = +""
  out << text.to_s
  out
end

def poke(item, element)
  item.dyn(label(element))
end

poke(Widget.new, "a")
poke(1, :b)
Widget.new.dyn(:sym)
