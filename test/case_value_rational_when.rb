# case over a number with a Rational `when`, or a Rational subject with a
# number `when`, compares by value, read as a value or as a statement.
x = (case 1
when 0r then puts "zero"
end)
p x

p(case 2
  when 1r then :one
  when 2r then :two
  end)

n = 3
p(case n
  when 3/1r then "r"
  when 1.5 then "f"
  else "e"
  end)

f = 2.0
p(case f
  when 2r then "r"
  end)
case f
when 2r then puts "stmt r"
end

r = 1/2r
p(case r
  when 0.5 then "f"
  end)
p(case r
  when 1 then "i"
  when 2/4r then "half"
  else "no"
  end)
case r
when 1 then puts "stmt i"
when 0.5 then puts "stmt f"
end

p(case 1
  when 1/2r then "half"
  else "other"
  end)
