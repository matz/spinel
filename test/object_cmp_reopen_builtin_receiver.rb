# A program's Object#<=> is not what an Integer, a Float or an Array
# answers: their own <=> runs, nil against an object with no #coerce or
# #to_ary, while the program's objects take the program's method.
class Object
  def <=>(other) = 5
end

class R; end

class Num
  def coerce(other) = [other, 2]
end

r = R.new
p(1 <=> r)
p(1.5 <=> r)
p(1 <=> 2)
p(2.5 <=> 1)
p(r <=> 1)
x = [1, "s"][0]
p(x <=> r)
p([1] <=> r)
p([1] <=> [2])
p(1 <=> Num.new)
p(3 <=> Num.new)
p(1.0 <=> Num.new)
