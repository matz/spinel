# A block that ends in a number's operator over a call no class answers,
# beside another whose value is boxed: the first raises, the second answers.
def try
  r = yield
  p r
rescue NoMethodError => e
  puts e.name
end
b = []
try { 2 * b.steps }
try { 2.5 + b.steps }
try { 2 ** nil.foo }
try { [1, "s"][b.size] }
try { [1, "s"][b.size + 1] }

def each_of(x) = x.map { |q| yield q }
begin
  each_of([1]) { |q| q * b.steps }
rescue NoMethodError => e
  puts e.name
end
p each_of([0, 1]) { |q| [1, "s"][q] }
