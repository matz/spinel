# A String built with `+""` and `<<` by a method, passed to a method a
# boxed receiver's dispatch reaches: the dispatch holds the argument as its
# bytes, and the arm that binds it again took that bytes temp for the
# String's handle, so the C did not compile. The arm takes the handle of
# the temp the dispatch holds.

class Object
  def dyn(name)
    puts "dyn #{name}"
  end

  def grow(s)
    s << "!"
    s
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

# the callee's append reaches the String the caller handed on
def poke2(item, element)
  item.grow(label(element))
end

p poke2(Widget.new, "c")
p poke2(2.5, :d)

# a sequence ending in the call
def poke3(item, element)
  n = 0
  item.dyn((n += 1; label(element)))
  n
end

p poke3(Widget.new, "e")
p poke3(nil, :f)
