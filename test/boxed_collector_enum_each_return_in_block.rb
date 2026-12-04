# A method whose boxed receiver's `each { }` may hold a collector's
# Enumerator: the block is also handed on as a proc, and a `return` in it
# still leaves the method (it compiled to a C return of the wrong type),
# beside the `next` and `break` of the same block.
def first_match(want, list)
  list.each { |x| return x if x.to_s == want }
  nil
end

def first_long(list)
  list.each do |x|
    next if x.to_s.size < 2
    return x.to_s.upcase
  end
  "none"
end

def until_stop(list)
  seen = []
  list.each do |x|
    break if x.to_s == "stop"
    seen << x.to_s
  end
  seen.join(",")
end

def count_before(list)
  n = 0
  list.each { |x| return n if x.to_s == "c"; n += 1 }
  -1
end

boxed = ARGV.empty? ? [:a, :bb, :c, :stop, :d] : { a: 1 }
p first_match("c", boxed)
p first_match("z", boxed)
p first_long(boxed)
p until_stop(boxed)
p count_before(boxed)
p first_match("bb", [:a, :bb, :c].map)
p first_long([:a, :b].select)
p until_stop([:x, :stop].reject)
p count_before([:a, :c].map)
