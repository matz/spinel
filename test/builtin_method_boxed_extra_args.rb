# A builtin's Method called boxed with arguments the builtin does not take
# raises what CRuby raises: case-mapping options are checked (too many, an
# unknown one, :fold off downcase) where they were ignored, and a variadic
# builtin called with fewer than it needs is the ArgumentError. The same
# holds for the options or arguments a splat spreads into the call.

def try
  yield
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end

s = "abc"
try { p [s.method(:upcase)][0].call(1, 2, 3) }
try { p [s.method(:upcase)][0].call(:ascii) }
try { p [s.method(:upcase)][0].call(:ascii, :turkic) }
try { p [s.method(:downcase)][0].call(:bogus) }
try { p [s.method(:downcase)][0].call(:fold) }
try { p [s.method(:capitalize)][0].call(1) }
try { p [s.method(:swapcase)][0].call(:fold) }
try { p [:sym.method(:upcase)][0].call(1, 2, 3) }
m = s.method(:upcase)
m = nil if ARGV.size > 99
try { p m.call(:turkic) }
try { p m.call(:lithuanian, :turkic, :fold) }

opts = [1, 2, 3]
try { p s.upcase(*opts) }
fold = [:fold]
try { p s.upcase(*fold) }
try { p s.downcase(*fold) }
none = []
try { p s.capitalize(*none) }

t = "a,b,c"
try { p [t.method(:delete)][0].call }
try { p [t.method(:count)][0].call }
p [t.method(:delete)][0].call(",")
p [t.method(:count)][0].call(",")
try { p t.delete(*none) }
try { p t.count(*none) }
try { p [t.method(:start_with?)][0].call }
