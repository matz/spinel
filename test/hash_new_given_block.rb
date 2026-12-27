# A block a method hands on to Hash.new still shares its maker's locals once that method has returned, and a lambda
# given to Hash.new must take two arguments.
def counting(&b) = Hash.new(&b)
n = 0
c = counting { |hash, k| n += 1; hash[k] = "#{k}#{n}" }
p c[:a], c[:b], c[:a], n

def pair(&b)
  x = Hash.new(&b)
  [x, Hash.new(&b)]
end
sum = 0
x, y = pair { |_h, k| sum += k }
p x[1], y[2], x[3], sum

class Index < Hash
  def initialize(&b) = super(&b)
end
seen = []
i = Index.new { |_h, k| seen << k; k.to_s }
p i[1], i[:z], seen

def through(&b) = counting(&b)
last = nil
t = through { |_h, k| last = k; 0 }
p t["q"], last

[-> { 1 }, ->(a) { a }, ->(a, b, c) { a }].each do |l|
  Hash.new(&l)
rescue TypeError => e
  puts e.message
end
def build(k, ...) = k.new(...)
begin
  build(Hash, &->(a) { a })
rescue TypeError => e
  puts e.message
end
p Hash.new(&->(*a) { a.size })[1], Hash.new(&->(a, b = 1, c = 2) { b })[3], Hash.new(&->(_h, k) { k * 2 })[4]
p Hash.new(&proc { |h| h.size })[9]
none = nil
p Hash.new(&none)[1]
