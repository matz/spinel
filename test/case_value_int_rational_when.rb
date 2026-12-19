# A case on an Integer whose value is used, with a Rational or an
# imaginary literal in a `when`: the C compared the sp_int subject with
# the sp_Rational by `==` and did not compile. It tests them as the case
# statement does: `when 2r` matches 2, `when 0.5r` matches no Integer,
# `when 0i` matches 0.

def pick(n)
  x = (case n
       when 0r then "zero"
       when 0.5r then "half"
       when 2r then "two"
       end)
  x
end
p pick(0), pick(1), pick(2)

y = (case 1
     when 0r then puts "zero"
     end)
p y

def imag(n) = (case n when 0i then :zero else :other end)
p imag(0), imag(3)

# an imaginary label whose part is a Float matches only when that part is zero
def fimag(n)
  case n
  when 1.0i then p :one_i
  when 0.0i then p :zero_i
  else p :other
  end
  (case n when 1.0i then :one_i when 0.0i then :zero_i else :other end)
end
p fimag(0), fimag(1)
