# A method copied per settled argument type (a type clone) keeps a
# `v.is_a?(Float)` arm only where v may be a Float: the copy for a true or
# false argument drops it, so `v - v` there is not typed on two booleans
# (roundhouse's JSON encoder has this shape).
def f(v)
  return v - v if v.is_a?(Float)
  0.0
end

def g(v)
  if v.is_a?(Float)
    v - v
  else
    0.0
  end
end

def json_number(v)
  return (v - v == 0.0 ? v.to_s : "null") if v.is_a?(Float)
  v.to_s
end

p f(1.5)
p f(true)
p f(false)
p g(2.5)
p g(true)
puts json_number(1.25)
puts json_number(true)
puts json_number(false)
