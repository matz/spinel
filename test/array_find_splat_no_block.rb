# find, detect and rfind with no block: a splat on an Array out of a mixed Array gives the Enumerator, and a call with
# too many arguments on an Array subclass raises ArgumentError in a program that has more than one.
class Row < Array; end

none = []
one = [-> { :none }]
p [[1, 2, 3], 5].first.find(*none).first(2)
p [[1, 2, 3], 5].first.detect(*none).first(2)
p [[1, 2, 3], 5].first.find(*one).first(2)
p [[1, 2, 3], 5].first.detect(*one).first(2)
p [[1, 2, 3], 5].first.find(&nil).first(2)

def try
  r = yield
  p r
rescue ArgumentError => e
  puts e.message
end
try { Row.new([1, 2, 3]).find(1, 2) }
try { Row.new([1, 2, 3]).find(1, 2) { |x| x == 2 } }
try { Row.new([1, 2, 3]).detect(1, 2) }
try { Row.new([1, 2, 3]).detect(1, 2) { |x| x == 2 } }
try { Row.new([1, 2, 3]).rfind(1, 2) }
%i[find detect rfind].each { |m| try { Row.new([1, 2, 3]).send(m, 1, 2) } }
try { Row.new([1, 2, 3]).send(:find, 1, 2) }
try { Row.new([1, 2, 3]).find { |x| x == 2 } }

# a computed name on a receiver that may have no find
class Plain; end
two = (0...2).to_a
%w[find detect rfind].map(&:to_sym).each do |name|
  [[1, 2], 5, nil, "s", Plain.new].each do |x|
    x.send(name, *two)
  rescue => e
    p [name, x.class, e.class, e.message]
  end
end
