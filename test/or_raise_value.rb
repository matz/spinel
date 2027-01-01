# The value of `v || raise(...)` is v, whatever form the right side that
# never returns has.
def try(label)
  puts "#{label}: #{yield.inspect}"
rescue StandardError => e
  puts "#{label}: #{e.class} #{e.message}"
end

def index(a) = a.index(5) || raise("no index")
def float(a) = a[0] || raise(ArgumentError, "no float")
def name(h) = h["name"] || (raise KeyError, "no name")
def sym(a) = a.first || fail("no symbol")
def flag(a) = a[0] || raise("not true")
def none(_) = nil || raise("always")
def both(a) = a.index(1) || a.index(2) || raise("neither")
def list(h) = h[:list] || raise("no list")
def caught(a) = catch(:done) { a.index(5) || throw(:done, "thrown") }

try("index") { index([4, 5]) + 1 }
try("index") { index([4]) + 1 }
try("float") { float([1.5]) * 2 }
try("float") { float([]) }
try("name") { name({ "name" => "a" }) + "b" }
try("name") { name({ "x" => "a" }) }
try("sym") { sym([:a]) }
try("sym") { sym([]) }
try("flag") { flag([true]) }
try("flag") { flag([false]) }
try("none") { none(1) }
try("both") { both([2]) }
try("both") { both([3]) }
try("list") { list({ list: [1] }) << 2 }
try("list") { list({}) }
try("caught") { caught([5]) }
try("caught") { caught([4]) }

# a raise the program defines answers a value
class Quiet
  def raise(message) = "quiet #{message}"
  def index(a) = a.index(5) || raise("no index")
end
try("quiet") { Quiet.new.index([5]) }
try("quiet") { Quiet.new.index([4]) }
