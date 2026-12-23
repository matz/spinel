# A to_h block on a value that may be another kind, where the block can
# leave by `return`: each answer is checked as it comes, so the block runs
# no further than CRuby's, and the return leaves the method around it
a = ARGV.size > 99 ? "s" : [1, 2, 3]
def pick(v, stop)
  v.to_h do |x|
    return :early if x == stop
    puts "saw #{x.inspect}"
    [x, x.to_s]
  end
end
p pick(a, 2)
p pick(a, 9)
def bad(v)
  v.to_h do |x|
    return :never if x == 99
    puts "run #{x}"
    x == 2 ? 5 : [x, x]
  end
rescue TypeError => e
  puts e.message
end
p bad(a)
def bad_len(v)
  v.to_h do |x|
    return :never if x == 99
    puts "len #{x}"
    x == 2 ? [x] : [x, x]
  end
rescue ArgumentError => e
  puts e.message
end
p bad_len(a)
b = ARGV.size > 99 ? "s" : {a: 1, b: 2}
def hh(v)
  v.to_h { |k, w| return [k, w] if w == 2; [w, k] }
end
p hh(b)
l = lambda do |v|
  v.to_h { |x| return :lam if x == 2; [x, x] }
end
p l.call(a)
def each_twice
  yield 1
  yield 2
end
def in_yield(a)
  each_twice { |i| a.to_h { |x| return [:y, i, x] if x == i + 1; [x, i] } }
  :no
end
p in_yield(a)
class K
  define_method(:dm) { |v| v.to_h { |x| next [x, 0] if x == 1; return :dm if x == 3; [x, 1] } }
end
p K.new.dm(a)
