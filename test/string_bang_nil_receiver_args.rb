# A nil element or attribute receiver raises after the arguments of the
# String mutator have run.
$log = []
def m(x) = ($log << x; x.dup)
def t
  yield
rescue NoMethodError => e
  puts e.class
ensure
  p $log
  $log = []
end
class Box; attr_accessor :v; def initialize(v) = @v = v; end
a = [+"abcb"]; k = a[0]; k << ""
b = Box.new(+"abcb"); j = b.v; j << ""; b.v = nil if ARGV.size == 0
t { a[5].sub!(m("b"), "b" => m("x")) }
t { a[5].gsub!(/#{m("b")}/, m("x")) }
t { v = a[5].gsub!(m("b"), "b" => m("x")); p v }
t { b.v.sub!(m("b"), "b" => m("x")) }
t { v = b.v.gsub!(/#{m("b")}/, "#{m("x")}y"); p v }
t { a[5].tr!(m("b"), m("x")) }
t { a[5].squeeze!(m("b")) }
t { a[5].concat(m("x"), m("y")) }
t { a[5].insert(0, m("x")) }
t { b.v.replace(m("x")) }
t { a[5].sub!(m("b")) { m("never") } }
t { a[5]&.sub!(m("b"), m("x")) }
t { a[5].sub!([1].map { m("b") }.first, ->(z) { z }.call(m("x"))) }
t { a[0].sub!(m("b"), "b" => m("x")); p a }
t { p b.v }
def kw(x) = x
h = { "k" => +"abc" }; q = h["k"]; q << ""
t { h["zz"].sub!("a", [1].map { m("x") }.first) }
t { a[5].gsub!("a", m("x") + m("y")) }
t { a[5].sub!(m("b"), h["k"]) }
t { a[5].tr!("a", a[0].length > 0 ? m("x") : "y") }
def inside(a) = a[5].gsub!(m("b"), "b" => m("x"))
t { inside(a) }

# a case mapping's option has run when the nil receiver is read
$opts = 0
def opt = ($opts += 1; :ascii)
list = [+"abc"]
%i[upcase! downcase! capitalize! swapcase!].size.times do |i|
  begin
    case i
    when 0 then list[5].upcase!(opt)
    when 1 then list[5].downcase!(opt)
    when 2 then list[5].capitalize!(opt)
    else list[5].swapcase!(opt)
    end
  rescue NoMethodError => e
    p e.message
  end
  p $opts
end
