# `when obj` runs a === which the program gives Object or Kernel, unless the
# object's class has one of its own.
module Kernel
  def ===(o) = o == 1 || o == "x"
end
class C; end
class D
  def ===(o) = o == 2
end
class E < C; end
def t(v) = v
o = Object.new

[1, 2].each do |n|
  case n
  when C.new then puts "C #{n}"
  else puts "no #{n}"
  end
  case n
  when D.new then puts "D #{n}"
  else puts "no #{n}"
  end
  case n
  when o then puts "o #{n}"
  else puts "no #{n}"
  end
  r = case n
      when E.new then :e
      else :no
      end
  p r
end
case "x"
when Integer then p :i
when C.new then p :c
else p :no
end
x = [C.new, D.new][ARGV.size]
case 1
when x then p :x
else p :no
end
case [1]
when C.new then p :array
else p :no
end
p C.new === 1, o === 1, o === 2
