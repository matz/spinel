# equal? and eql? of a number run their receiver, first, whatever kind of
# value the argument holds.
def int = (puts "int"; 3)
def flt = (puts "flt"; 3.5)
def pick(i)
  [1, "s", nil, 3, 3.5][i]
end
str = pick(1)
three = pick(3)
half = pick(4)
p int.equal?(str), int.eql?(str), int.equal?(three)
p flt.equal?(str), flt.eql?(str), flt.eql?(half)
p int.eql?((puts "arg"; str))
