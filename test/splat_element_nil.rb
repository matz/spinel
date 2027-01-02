# A nil in an Array of Integers or Floats reaches the parameter its element
# binds: of a block a lone Array spreads over, and of a method a splat fills.
ints = [1, 2]
ints[3] = 9
floats = [1.5, nil, 2.5]
floats[3] = 3.5

def lone(v) = yield(v)
p lone(ints) { |a, b, c, d| [a, b, c, d] }
def lone_float(v) = yield(v)
p lone_float(floats) { |a, b| b }
def optional(v) = yield(v)
p optional(ints) { |a, b, c = 5, d = 6, e = 7| [c, d, e] }
def splat(v) = yield(*v)
p splat(ints) { |a, b, c| c.nil? }
def called(v, &b) = b.call(v)
p called(ints) { |a, b, c| c }
p 5.instance_exec(ints) { |a, b, c| [a, b, c] }

# what the block answers is spread over its own parameters
def nested(x) = yield(yield(x + 1))
p nested(3) { |a, b| [a, b] }
def nested_float(x) = yield(yield(x))
p nested_float(1.5) { |a, b, c| u = a; [u, b, c] }

def four(a, b, c, d) = [a, b, c, d]
p four(*ints)
def default(a, b, c = 5, d = 6) = c
p default(*ints)
def rest(a, *r) = r
p rest(*ints)
def rest_float(a, *r) = [a, r]
p rest_float(*floats)
class Point
  attr_reader :z
  def initialize(x, y, z, w) = @z = z
end
p Point.new(*ints).z
def add(a, b, c, d) = a + c
begin
  add(*ints)
rescue TypeError => e
  puts e.message
end

# a parameter after a rest, and the rest itself
def post(v) = yield(v)
p post(ints) { |a, *r, e| [a, r, e] }
def post_method(*r, d, e) = d
p post_method(*ints)

# The nil as the key of a Hash in a constant or an instance variable, and as the member of a Struct.
COUNTS = { 1 => 1 }
def count(a, b, c, d) = (COUNTS[c] = 1; COUNTS)
class Tally
  def initialize = @h = Hash.new(0)
  def add(a, b, c, d) = (@h[c] += 1; @h)
end
def each_of(x) = yield(*x)
def hold(a, b, c, d) = Struct.new(:q).new(c).to_a
gap = [1, 2]
gap[3] = 9
p count(*gap), Tally.new.add(*gap), hold(*gap)
each_of(gap) { |a, b, c, d| COUNTS[d] ||= c }
p COUNTS

# a plain nil beside splats is a key of an Integer-keyed Hash
def held(n) = n > 0 ? n : nil
SPLAT_KEYS = { 1 => 1 }
def put_key(a, b)
  SPLAT_KEYS[a] = 1
  SPLAT_KEYS
end
lead = ARGV.empty? ? [] : [7]
p put_key(*lead, held(0), 2)

# a splat of a local that holds a literal of known length
def known
  xs = [1, held(0), 3]
  yield(*xs)
end
p known { |a, b| b }
def known_all(&b)
  xs = [1.5, [2.5][4], 3.5]
  b.call(0, *xs)
end
p known_all { |a, b, c, *r| [a, b, c, r] }

# ...and where the program never shows the key
def sized(a, b)
  SPLAT_KEYS[a] = b
  SPLAT_KEYS.size
end
late = { 5 => 6 }[1]
pair = [late, 2]
p sized(*pair)
MERGED_KEYS = { 7 => 8 }
def merged(a, b) = MERGED_KEYS.merge!({ a => b }).size
p merged(*pair)
OBJ_KEYS = { 7 => 8 }
def by_obj(a, b)
  OBJ_KEYS[a] = b
  OBJ_KEYS.size
end
kept = method(:by_obj)
p kept.call(*pair)
MULTI_KEYS = { 7 => 8 }
def by_multi(a, b)
  MULTI_KEYS[a], rest = b, 2
  MULTI_KEYS.size + rest
end
p by_multi(*pair)
COUNTED_KEYS = Hash.new(0)
def paired(x) = [x, 2]
def by_count(a, b)
  COUNTED_KEYS[a], rest = b, 2
  first, COUNTED_KEYS[a] = rest, b
  COUNTED_KEYS.size + first
end
late_pair = paired([1, 2][7])
p by_count(*late_pair)
p COUNTED_KEYS
