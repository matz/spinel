# to_set of a value with no Enumerable, and to_str of an Exception, have no such method.
def try
  p yield
rescue NoMethodError => e
  puts e.message
rescue TypeError => e
  puts "TE #{e.message}"
end
class Own < StandardError
  def to_str = "own to_str"
end
class Plain < StandardError; end
e = RuntimeError.new("m")
try { e.to_str }
try { Plain.new("pl").to_str }
try { Own.new("o").to_str }
try { "a" + Own.new("o") }
begin
  raise "x"
rescue => r
  try { r.to_str }
  try { r.message }
end
v = [RuntimeError.new("q"), 1][0]
try { v.to_str }
try { Time.at(0).utc.to_set }
try { proc { }.to_set.size }
try { String.to_set }
try { /a/.to_set }
try { 1.method(:+).to_set.size }
m = "ab".match(/a/)
try { m.to_set }
try { e.to_set }
t = nil
p t&.to_set, e.respond_to?(:to_str), m.respond_to?(:to_set)
p [1, 1].to_set.size, (1..3).to_set.size, { a: 1 }.to_set.size, [1].each.to_set.size, "ab".each_char.to_set.size
class Many; include Enumerable; def each = yield(1); end
p Many.new.to_set.size
