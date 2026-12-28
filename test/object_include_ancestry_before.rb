# Questions about a module among the ancestors, asked ahead of the include that gives it to Object and after it: include?,
# is_a?, ===, when and the ancestors list, of a class of the program's, of builtin values and of nil
module N
  def zed = 1
end
class A; end

def kind(x)
  case x
  when N then :n
  when Integer then :i
  else :other
  end
end
def asks(x) = [x.is_a?(N), N === x, x.class.include?(N)]
def all
  p asks(1), asks("s"), asks(nil), asks(A.new)
  p kind(1), kind("s"), kind(nil), kind(A.new)
  p 1.is_a?(N), "s".is_a?(N), nil.is_a?(N), 1.5.kind_of?(N), [1].is_a?(N), A.new.is_a?(N)
  p Object.include?(N), A.include?(N), Integer.include?(N), A.ancestors, Object.ancestors.include?(N), Object < N
end

all
include N
puts "included"
all
