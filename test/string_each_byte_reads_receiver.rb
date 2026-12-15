# String#each_byte with a block walked a copy of the receiver taken at the
# call, so bytes the block appended were never yielded and emptying the
# String did not end the loop. CRuby reads the String's current length and
# bytes on every turn; each_codepoint and codepoints do the same for a
# String that is single-byte at the call, and walk any other String's
# codepoints as they were at the call.
# spinel: share
x = +"abc"
x.each_byte { |b| x << "d" if x.size < 5; p b }

x = +"abc"
p(x.bytes { |b| x.clear if b == 97; p b })

def walk(s)
  out = []
  s.each_byte { |b| s << "!" if s.size < 4; out << b }
  out
end
p walk(+"ab")

class Buf
  def initialize = @s = +"xy"

  def run
    r = []
    @s.each_byte { |b| @s << "z" if @s.size < 3; r << b }
    r
  end
end
p Buf.new.run

x = +"ab"
p(x.codepoints { |c| x << "z" if x.size < 4; p c })

x = +"ab"
x.each_codepoint { |c| x << "あ" if x.size < 3; p c }

x = +"あ"
x.each_codepoint { |c| x << "い" if x.size < 3; p c }

x = "ab\xff".b
x.each_codepoint { |c| x << "\xfe".b if x.bytesize < 5; p c }
