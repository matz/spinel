# A Range that ends at Float::INFINITY, out of a value that is an Array too,
# is walked until the block leaves, as an endless one is.
def each_past(r, n)
  r.each { |x| return x if x > n }
  :none
end
p each_past(1..Float::INFINITY, 3)
p each_past(1...Float::INFINITY, 5)
p each_past(1.., 3)
p each_past([4, 5], 3)
p each_past(1..9, 3)
p each_past(1..4.5, 3)
p each_past(1..4.5, 4)
p each_past(1...4.0, 3)
p each_past(3..1.5, 0)
p each_past(1..-Float::INFINITY, 0)

[(1..Float::INFINITY), [1, 9], (2..Float::INFINITY)].each do |q|
  p(q.each { |x| break x if x > 3 })
end

def for_past(r)
  for x in r
    return x if x > 3
  end
end
p for_past(1..Float::INFINITY)
p for_past([7])

def indexed(r) = r.each_with_index { |x, i| return [x, i] if x > 3 }
p indexed(1..Float::INFINITY)
p indexed([4])

def found(r) = r.find { |x| x > 3 }
p found(1..Float::INFINITY)
p found([4])

def taken(r) = r.take_while { |x| x < 4 }
p taken(1..Float::INFINITY)
p taken([1, 5])

def folded(r) = r.inject { |a, x| return a if a > 9; a + x }
p folded(1..Float::INFINITY)
p folded([4])

def index_of(r) = r.find_index { |x| x > 3 }
p index_of(1..Float::INFINITY)
p index_of([4])

def any_past(r) = r.any? { |x| x > 3 }
p any_past(1..Float::INFINITY)
p any_past([1])

# the ends that cannot be walked raise as before
[(1.0..Float::INFINITY), (nil..3)].each do |r|
  begin
    p each_past([r, [1]].first, 3)
  rescue TypeError => e
    puts "#{e.class}: #{e.message}"
  end
end
