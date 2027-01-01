# value on an element of a mixed Array: a Thread has one, an Integer has none
class Own
  def value = 9
end
Pair = Struct.new(:value)

def try
  p yield
rescue NoMethodError => e
  puts e.message
end

th = Thread.new { 5 }
mixed = [th, 1, "s", :sym, 1.5, nil, [2], { a: 1 }, Own.new, Pair.new(4)]
mixed.each { |x| try { x.value } }
try { [[:own, []], th][0].value }
try { [1, th][0]&.value }
try { [nil, th][0]&.value }
try { [1, th][0].send(:value) }
try { mixed.first(2).map(&:value) }

def read(x) = x.value
try { read([1]) }
try { read(th) }

begin
  throw :gone, 8
rescue UncaughtThrowError => e
  try { [e, th][0].value }
end
