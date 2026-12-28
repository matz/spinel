# a wrapper whose require has a long elsif chain, one with many arms of one kind before the last, a path in nested
# parentheses, one whose argument would grow without an end, and locals that each have many arms reading the one before
def chain(name, k)
  require_relative(if k == 0 then name
  elsif k == 1 then name
  elsif k == 2 then name
  elsif k == 3 then name
  elsif k == 4 then name
  elsif k == 5 then name
  elsif k == 6 then name
  elsif k == 7 then name
  elsif k == 8 then name
  elsif k == 9 then name
  elsif k == 10 then name
  elsif k == 11 then name
  else "wrapper_part_#{name}"
  end)
end
def pick(name, k)
  require_relative(case k
  when 1 then name
  when 2 then name
  when 3 then name
  when 4 then name
  when 5 then name
  when 6 then name
  when 7 then name
  when 8 then name
  when 9 then name
  when 10 then name
  when 11 then name
  when 12 then name
  when 13 then name
  when 14 then name
  when 15 then name
  when 16 then name
  else "wrapper_part_#{name}"
  end)
end
def nested(name) = require_relative(((((((name)))))))
def grow(name, left)
  return require_relative(name) if left == 0
  grow(name.gsub("x", name), left - 1)
end
def steps(name, k)
  l1 = case k
       when 1 then name
       when 2 then name
       when 3 then name
       when 4 then name
       when 5 then name
       when 6 then name
       when 7 then name
       when 8 then name
       when 9 then name
       when 10 then name
       else "wrapper_part_#{name}"
       end
  l2 = case k
       when 1 then l1
       when 2 then l1
       when 3 then l1
       when 4 then l1
       when 5 then l1
       when 6 then l1
       when 7 then l1
       when 8 then l1
       when 9 then l1
       when 10 then l1
       else l1
       end
  l3 = case k
       when 1 then l2
       when 2 then l2
       when 3 then l2
       when 4 then l2
       when 5 then l2
       when 6 then l2
       when 7 then l2
       when 8 then l2
       when 9 then l2
       when 10 then l2
       else l2
       end
  l4 = case k
       when 1 then l3
       when 2 then l3
       when 3 then l3
       when 4 then l3
       when 5 then l3
       when 6 then l3
       when 7 then l3
       when 8 then l3
       when 9 then l3
       when 10 then l3
       else l3
       end
  l5 = case k
       when 1 then l4
       when 2 then l4
       when 3 then l4
       when 4 then l4
       when 5 then l4
       when 6 then l4
       when 7 then l4
       when 8 then l4
       when 9 then l4
       when 10 then l4
       else l4
       end
  l6 = case k
       when 1 then l5
       when 2 then l5
       when 3 then l5
       when 4 then l5
       when 5 then l5
       when 6 then l5
       when 7 then l5
       when 8 then l5
       when 9 then l5
       when 10 then l5
       else l5
       end
  l7 = case k
       when 1 then l6
       when 2 then l6
       when 3 then l6
       when 4 then l6
       when 5 then l6
       when 6 then l6
       when 7 then l6
       when 8 then l6
       when 9 then l6
       when 10 then l6
       else l6
       end
  l8 = case k
       when 1 then l7
       when 2 then l7
       when 3 then l7
       when 4 then l7
       when 5 then l7
       when 6 then l7
       when 7 then l7
       when 8 then l7
       when 9 then l7
       when 10 then l7
       else l7
       end
  require_relative(l8)
end
p chain("a", 99), WrapPartA.hi
p pick("b", 99), WrapPartB.hi
p nested("wrapper_part_c"), WrapPartC.hi
begin
  grow("xx", 0)
rescue LoadError
  puts "no file"
end
p steps("d", 99), WrapPartD.hi
