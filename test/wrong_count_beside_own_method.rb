# A builtin value's ArgumentError for a count its method refuses, where a class
# of the program, or a reopened builtin, has a method of the name.
class String
  def first(n = 1) = self[0, n]
  def count(a, b) = [:own, a, b]
  def reduce(a, b) = [:own, a, b]
end

class Own
  def map(x) = [:own, x]
  def fetch(a) = [:own, a]
  def slice(a) = [:own, a]
  def to_s(a = 1, b = 2) = "own"
  def fill(a, b, c, d = 0) = [:own, a, b, c, d]
end

def try(name)
  puts "#{name}: #{yield.inspect}"
rescue ArgumentError, NoMethodError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

[[3], "abc", { a: 1 }, 1..3, 5, nil, Own.new].each do |x|
  try("first") { x.first(1, 2) } unless x.is_a?(Own)
  try("count") { x.count("a", "b") } unless x.is_a?(Own)
  try("reduce") { x.reduce } unless x.is_a?(Own)
  try("map") { x.map(1) } unless x.is_a?(String)
  try("map with a block") { x.map(1, 2) { |y| y } } unless x.is_a?(Own)
  try("fetch") { x.fetch } unless x.is_a?(Own)
  try("slice") { x.slice(0, 1, 2) } unless x.is_a?(Own)
  try("to_s") { x.to_s(2, 3, 4) }
end

# with a block argument, which may be nil: a count refused either way
[proc { |y| y }, nil].each do |t|
  [[3], { a: 1 }, 1..3, 5].each do |x|
    try("map with &t") { x.map(1, 2, &t) }
    try("first with &t") { x.first(1, 2, &t) }
  end
  [[3], Own.new].each do |x|
    try("fill with &t (#{t ? 'blk' : 'nil'})") { x.fill(1, 2, 3, 4, &t) }
  end
  [[3], "abc"].each do |x|
    try("reduce with &t (#{t ? 'blk' : 'nil'})") { x.reduce(1, 2, 3, &t) }
  end
end
t_nil = nil
[[3], Own.new].each do |x|
  try("fill with static nil &t") { x.fill(1, 2, 3, 4, &t_nil) }
end

# forwarded &b resolved to a caller's literal block is never nil
def fwd_fill3(xs, &b)
  xs.each { |x| try("fwd fill3") { x.fill(1, 2, 3, &b) } }
end
fwd_fill3([[3], Own.new]) { 1 }

# a count the value's own class takes goes through
[[3, 4], { a: 1 }, 1..3, 255].each do |x|
  try("first") { x.first(1) }
  try("to_s") { x.to_s(2) }
  try("slice") { x.slice(0, 1) }
end

# the arguments run first, and the receiver and they run once
n = 0
r = [[3], Own.new][0]
try("order") { (n += 1; r).map((n += 10)) }
p n
