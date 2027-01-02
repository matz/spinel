def log(x)
  p x
  x
end

def need(x = log(:x), a: log(:a), b:, c: log(:c))
  [x, a, b, c]
end

[{}, {z: 1}, {b: 1, z: 2}, {"s" => 1, b: 1}].each do |kw|
  begin
    need(**kw)
  rescue ArgumentError => e
    p e.message
  end
end
p need(b: 1), need(2, b: 1, c: nil), need(b: 1, a: false)

def sees(x = binding.local_variable_get(:k), k: 1, n: binding.local_variable_get(:rest).size, **rest)
  [x, k, n]
end
p sees, sees(k: 3, z: 1), sees(n: 2)

def early(a: 1, b: (return a if a == 1), c: log(:later))
  :body
end
p early, early(b: 2)

call = ->(x: binding.local_variable_get(:y), y:, **rest) { [x, y, rest] }
p call.call(y: 4, z: 5)

def expression(x = binding.local_variable_get(:y), y: 1 + 2)
  [x, y]
end
p expression, expression(y: 5)

# two keyword parameters can have the name _
def twice(_: (return :early if true), _: 2) = :body
def both(_: (puts "one"), _: 2, _a: (puts "two")) = :body
p twice, both

# a return in a default has a :return event and no :call
def left(a: 1, b: (return a if a == 1)) = 2
def left_pos(x, y = (return x if x)) = 3
events = []
trace = TracePoint.new(:call, :return) do |t|
  events << [t.event, t.method_id, (t.return_value if t.event == :return), t.lineno] if t.method_id.start_with?("left")
end
trace.enable
p left, left_pos(7), left(a: 2)
trace.disable
events.each { |e| p e }

# Destructuring runs after positional and keyword defaults.
def unpack((head, (x, y), *tail), other = head, key: x)
  [head, x, y, tail, other, key]
end
p unpack([1, [2]])
p unpack([3, [4, 5], 6], 7, key: 8)
p ->((a, b), x = a) { [a, b, x] }.call([1, 2])
p proc { |(a, b), x = a| [a, b, x] }.call([1, 2], 3)

class Pair
  def initialize(name) = @name = name
  def to_ary
    p @name
    [1, 2]
  end
end
def both_ends((a, b), middle = log(:middle), (c, d), key: log(:key), required:)
  [a, b, middle, c, d, key, required]
end
p both_ends(Pair.new(:first), Pair.new(:last), required: 4)
begin
  both_ends(Pair.new(:first), Pair.new(:last))
rescue ArgumentError => e
  p e.message
end
