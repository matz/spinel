# each_char, each_byte and each_codepoint on a value that may be a String
# or an object of a class of the program with methods of those names:
# the String's arm made a list of every element before the block ran, so a
# block that leaves early cost the whole String, and a block that changes
# the String saw none of it
class Tape
  def initialize(s) = @s = s
  def each_char(&b) = @s.each_char(&b)
  def each_byte(&b) = @s.each_byte(&b)
  def each_codepoint = @s.each_codepoint { |cp| yield cp }
end

def first3(v)
  out = []
  v.each_char { |c| out << c; break if out.size == 3 }
  out
end
def first_wide(v)
  v.each_char { |c| return c if c.bytesize > 1 }
  nil
end
vals = ["héllo", Tape.new("wörld"), "", "ab" * 300_000 + "é"]
p first3(vals[0]), first3(vals[1]), first3(vals[2]), first_wide(vals[0]), first_wide(vals[1]), first_wide(vals[2])
200.times { first3(vals[3]) }
p first_wide(vals[3])

def walk(v, how)
  seen = []
  r = case how
      when :char then v.each_char { |c| seen << c; v << "!" if v.is_a?(String) && seen.size == 1 }
      when :byte then v.each_byte { |b| seen << b; v << "z" if v.is_a?(String) && seen.size == 1 }
      when :cp then v.each_codepoint { |cp| seen << cp; v << "y" if v.is_a?(String) && seen.size == 1 }
      end
  [seen, r.class]
end
[:char, :byte, :cp].each do |how|
  p walk(+"ab", how), walk(+"é", how), walk(Tape.new("ok"), how)
end

# the call answers the String it walked
s = +"xy"
v = [s, Tape.new("q")]
p v[0].each_char { }.equal?(s), v[0].each_byte { }.equal?(s), v[0].each_codepoint { }.equal?(s)

# a frozen String and one the block empties
f = "fro".freeze
got = []
[f, Tape.new("t")][0].each_char { |c| got << c }
p got
e = +"abc"
got = []
[e, Tape.new("t")][0].each_byte { |b| got << b; e.clear }
p got, e
