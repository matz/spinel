# A Method in a when arm gets the subject whatever its type, wherever the Method is held
SAME = 3.method(:==)
def abc?(x) = x.to_s == "abc"
ABC = method(:abc?)
def nothing?(x) = x.nil?
NOTHING = method(:nothing?)

class Holder
  def initialize(m) = @m = m
  def try(x)
    case x
    when @m then :match
    else :no
    end
  end
end

def ask(x)
  case x
  when SAME then :same
  when ABC then :abc
  else :no
  end
end

p ask("abc"), ask(:abc), ask(3), ask(3.0), ask(nil), ask([1])
h = Holder.new("a".method(:==))
p h.try("a"), h.try(1), h.try(nil)
list = [3.method(:==), "a".method(:==)]
case "a"
when list[0] then p 0
when list[1] then p 1
end
i = [1, 2].index(9)
case i
when NOTHING then p :nothing
else p :something
end
m = 3.method(:==)
m = ABC if h
case "abc"
when m then p :match
end
