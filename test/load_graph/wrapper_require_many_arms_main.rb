# a wrapper whose require has a long elsif chain, one with many arms of one kind before the last, a path in nested
# parentheses, and one whose argument would grow without an end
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
p chain("a", 99), WrapPartA.hi
p pick("b", 99), WrapPartB.hi
p nested("wrapper_part_c"), WrapPartC.hi
begin
  grow("xx", 0)
rescue LoadError
  puts "no file"
end
