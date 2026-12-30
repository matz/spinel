# find, detect and count on an Enumerator, handed a splat: the splat's length
# picks the call, whatever block stands beside it.
def first_match(e, *a, &b) = e.find(*a, &b)
def how_many(e, *a, &b) = e.count(*a, &b)

p first_match([3, 1, 2].each) { |x| x > 1 }
p first_match([3, 1, 2].each) { |x| x > 5 }
p first_match([3, 1, 2].each, -> { :none }) { |x| x > 5 }
p first_match([3, 1, 2].each, nil) { |x| x > 5 }
p first_match([3, 1, 2].each_with_index) { |x, i| x > i && i > 0 }
p first_match([3, 1].each).class
p how_many([3, 1, 2].each) { |x| x > 1 }
p how_many([3, 1, 2].each)
p how_many([3, 1, 2, 1].each, 1)
p how_many({a: 1, b: 2}.each) { |k, v| v > 1 }
p how_many([3, 1, 2].each_with_index) { |x, i| x > i }

def literal(e, *a) = e.detect(*a) { |x| x > 1 }
p literal([3, 1, 2].each)
p literal([0, 1].each, -> { "none" })
begin
  literal([0, 1].each, 1, 2)
rescue ArgumentError => e
  puts e.message
end

# a splat of any value, and a block argument of any form
def note(s, v)
  puts s
  v
end
p note("recv", [1, 2].each).find(*note("arg", [])) { |x| x == 2 }
en = [1, 2, 3].each
one = proc { |x| x == 1 }
other = [-> { 5 }]
p en.find(*other, &one), en.detect(*other) { |x| x > 9 }
p en.find(*nil, &:even?), en.count(*[], &:odd?)

def anon(e, *, &) = e.find(*, &)
p anon([1, 2].each) { |x| x == 2 }
def yields(e, *a) = e.find(*a) { |x| yield x }
p yields((1..Float::INFINITY).each) { |x| x > 5 }
def safe(e, *a, &b) = e&.find(*a, &b)
p safe([1, 2].each) { |x| x > 1 }
p safe(nil) { |x| x > 1 }
