# spinel: gc-stress
def arm(r)
  p r
  r
end

r = 1/2r
p(case r
  when arm(2/3r) then :wrong
  when arm(3/6r) then :same
  end)
case r
when arm(2/4r) then p :match
else p :wrong
end

case r
when 0.5r then p :fraction
end
case [nil, 1].first
when 1r then p :wrong
else p :nil
end
case false
when 0r then p :wrong
else p :bool
end
p(case :symbol
  when 0.5r then :wrong
  else :symbol
  end)
case 1+0i
when 1r then p :real
end
