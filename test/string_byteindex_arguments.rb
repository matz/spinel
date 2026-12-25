# byteindex and byterindex convert their needle as index does
def t
  p yield
rescue => e
  p [e.class, e.message]
end
t { "abc".byteindex(nil) }
t { "abc".byteindex(true) }
t { "abc".byteindex(97) }
t { "abc".byteindex(:b) }
t { "abc".byterindex(nil) }
t { "abc".byterindex(true) }
t { "abc".byterindex(97) }
t { x = ["b", nil][ARGV.size]; "abc".byteindex(x) }
t { x = [nil, "b"][ARGV.size]; "abc".byteindex(x) }
t { x = [97, "b"][ARGV.size]; "abc".byterindex(x) }
t { "abc".index(nil) }
t { "abc".rindex(97) }
o = Object.new
def o.to_str = "c"
t { "abc".byteindex(o) }
t { "abc".byterindex(o) }
t { "héllo".byteindex("l", 3) }
t { "abcabc".byterindex(o, 4) }
t { "abc".byteindex(1.5, 1) }
t { "abc".byteindex([1]) }
# a Rational or a Complex
def needle(v) = (puts "needle"; v)
r = 3r
[-> { "abc".byteindex(1r) }, -> { "abc".byterindex(1i) }, -> { "abc".byteindex(r, 1) }, -> { "abc".byterindex(needle(2i), 2) },
 -> { "abc".index(1r) }, -> { "abc".rindex(1i) }, -> { "abc" + r }, -> { "abc".include?(r) }].each do |f|
  p f.call
rescue TypeError => e
  puts e.message
end
