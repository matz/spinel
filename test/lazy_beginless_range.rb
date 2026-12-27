# A lazy chain over a beginless Range raises TypeError at its first step,
# as each does, and reads nothing where nothing is taken.
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
try("map first") { (..3).lazy.map { |x| x + 1 }.first(1) }
try("first") { (..3).lazy.first(1) }
try("first0") { (..3).lazy.first(0) }
try("map first0") { (..3).lazy.map { |x| x }.first(0) }
try("take0") { (..3).lazy.map { |x| x }.take(0).to_a }
try("first none") { (...3).lazy.map { |x| x }.first }
try("to_a") { (..3).lazy.select { |x| x > 1 }.to_a }
try("each") { (..3).lazy.map { |x| x }.each { |x| p x } }
try("size") { (..3).lazy.map { |x| x }.size }
try("size take") { (..3).lazy.map { |x| x }.take(2).size }
try("src size") { (..3).lazy.size }
try("select size") { (..3).lazy.select { |x| x }.size }
r = (..3)
try("var") { r.lazy.map { |x| x + 1 }.first(1) }
try("var size") { r.lazy.map { |x| x }.size }
try("var size take") { r.lazy.map { |x| x }.take(2).size }
try("var take0") { r.lazy.map { |x| x }.take(0).to_a }
try("nil..3") { (nil..3).lazy.map { |x| x + 1 }.first(1) }
try("nil..") { (nil..).lazy.map { |x| x + 1 }.first(1) }
try("nil.. size") { (nil..).lazy.map { |x| x + 1 }.size }
try("nil..nil") { (nil..nil).lazy.map { |x| x + 1 }.first(1) }
def upto(n) = (..n).lazy.map { |x| x * 2 }.first(2)
try("param") { upto(3) }
l = (..3).lazy
try("held") { l.map { |x| x + 1 }.first(1) }
m = (..3).lazy.map { |x| x + 1 }
try("held map") { m.first(2) }
try("each_slice") { (..3).lazy.each_slice(2).first(1) }
try("include?") { (..3).lazy.map { |x| x }.include?(3) }
try("float") { (..3.5).lazy.map { |x| x }.first(1) }
try("bounded") { (1..3).lazy.map { |x| x + 1 }.to_a }
try("endless") { (1..).lazy.map { |x| x + 1 }.first(2) }
try("endless nil") { (1..nil).lazy.map { |x| x + 1 }.first(2) }
try("class") { (..3).lazy.map { |x| x }.class }
seen = []
try("end evaluated") { (..(seen << 1; 3)).lazy.map { |x| x }.first(1) }
p seen
try("var select size") { r.lazy.select { true }.size }
try("bounded select size") { b = (1..3); b.lazy.select { true }.size }
seen = []
try("take count") { r.lazy.take((seen << 1; 2)).size }
try("drop count") { r.lazy.drop((seen << 2; 2)).size }
try("select take count") { r.lazy.take((seen << 3; 2)).select { true }.size }
try("literal take count") { (..3).lazy.take((seen << 4; 2)).map { |x| x }.size }
try("literal select drop count") { (..3).lazy.select { true }.drop((seen << 5; 2)).size }
p seen

# no member read: the end, the least Integer, is not stepped below
p (...(-9223372036854775807 - 1)).lazy.map { |x| x }.first(0)
