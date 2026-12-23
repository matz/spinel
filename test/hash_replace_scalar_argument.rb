# Hash#replace with an argument that is not a Hash raises TypeError, and
# converts an object with to_hash.
def try
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

class TH; def to_hash = {b: 2}; end

sym = {a: 1}
str = {"a" => 1}
int = {1 => 2}
poly = {1 => "x", "k" => :v}
try { sym.replace(5) }
try { sym.replace(nil) }
try { sym.replace("x") }
try { sym.replace(:s) }
try { sym.replace(1.5) }
try { sym.replace(true) }
try { sym.replace([1]) }
try { str.replace(5) }
try { int.replace(nil) }
try { poly.replace(5) }
try { {}.freeze.replace(5) }
p sym, str, int, poly
sym.replace(TH.new)
p sym
str.replace(TH.new)
p str
