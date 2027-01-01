# spinel: gc-stress
# e.sum(*a) { } on an Enumerator, whose block breaks: the splat holds no start or one
def small(e, *a) = e.sum(*a) { |x| break x if x > 5; x }
p small([1, 2].each), small([1, 2].each, 10), small([1, 2].each, 1.5)
p small([1, 9].each), small([1, 9].each, 10)

counting = Enumerator.new { |y| i = 0; loop { y << (i += 1) } }
p small(counting), small(counting, 3)

begin
  small([1].each, 1, 2)
rescue ArgumentError => e
  puts e.message
end

def after(e, *a) = e.sum(100, *a) { |x| break :big if x > 5; x }
p after([1, 2].each), after([1, 9].each)
begin
  after([1].each, 2)
rescue ArgumentError => e
  puts e.message
end

def joined(e, *a) = e.sum(*a) { |x| break :last if x == "z"; x }
p joined(%w[a b].each, ""), joined(%w[a z].each, "")
begin
  joined(%w[a].each)
rescue TypeError => e
  puts e.message
end

def returned(e, *a)
  e.sum(*a) { |x| return [:left, x] if x > 1; x }
end
p returned([1, 2].each), returned([1].each), returned([1].each, 2)

# the receiver runs before the arguments, and each once
def source = (puts "source"; [1, 2].each)
def start = (puts "start"; [5])
p source.sum(*start) { |x| break x if x > 5; x }
