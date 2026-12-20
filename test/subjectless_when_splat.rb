def pick(list)
  case
  when *list then :hit
  else :miss
  end
end

p pick([])
p pick([false, nil])
p pick([nil, 1])
p pick([0])
p pick(nil)
p pick(1..0)
p pick(1..2)

ary = []
r = case
    when false, *ary then :ng
    when true, *ary then :ok
    end
p r

flags = [false, nil]
case
when *flags
  puts "statement: ng"
else
  puts "statement: ok"
end

case
when *[nil, "x"]
  puts "literal: hit"
end

n = 0
r = case
    when *[n += 1, false] then n
    end
p r
