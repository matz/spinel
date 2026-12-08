# Array#pack's Float directives take a number (rb_to_float): a String,
# true, a Symbol or a plain Object is a TypeError, a Rational, a Bignum or
# a Numeric of the program's own (by its #to_f) converts. A directive
# CRuby does not know, a NUL among them, is an ArgumentError, and `%`
# is not supported.
class Half < Numeric
  def to_f; 0.5; end
end

def t
  r = yield
  puts "ok #{r.bytesize} #{r.unpack("D*").inspect}"
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

fmt = "D"
t { [Object.new].pack(fmt) }
t { ["1.5"].pack("D") }
t { [true].pack("D") }
t { [:sym].pack("D") }
t { [1, "x"].pack("D2") }
t { [Rational(1, 4)].pack("D") }
t { [2**70].pack("D") }
t { [Half.new].pack("D") }
t { [1.5, 2].pack("D*") }
t { [1].pack("%") }
t { [1, 2, 3].pack("U\x00U") }
t { [1, 2].pack("C\x00C") }
t { [1].pack("y") }
t { [1.0].pack("D y") }
t { [1, 2].pack("C C # comment y\nC") }
t { ["a", "b"].pack("a\x00a") }
t { [1.5].pack("e\x00") }
