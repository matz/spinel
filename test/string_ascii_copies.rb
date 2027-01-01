require "stringio"
[(+" abc ").force_encoding("US-ASCII"), " abc ".b, " abc "].each do |s|
  copies = [s.strip, s.lstrip, s.rstrip, s.chop, s.delete_prefix(" "), s.delete_suffix(" ")]
  p copies.map { |copy| copy.encoding.name }
  p s.rpartition(/b/).map { |part| part.encoding.name }
  p s.split(/b/).map { |part| part.encoding.name }
  p s.rpartition(/z/).map { |part| part.encoding.name }
end
# content above ASCII that comes from elsewhere makes a US-ASCII String UTF-8
def us(x) = (+x).force_encoding("US-ASCII")
def enc(s) = puts("#{s.encoding} #{s.valid_encoding?}")
acc = "é"
enc us("hello").tr("h", acc)
enc us("hello").tr_s("l", acc)
s = us("hello"); s.tr!("h", acc); enc s
p (-s).equal?(-"éello")
s = us(" hello ").strip; s.insert(1, acc); enc s
s = us(" hello ").strip; s[0] = acc; enc s
s = us(" hello ").strip; s[1..2] = acc; enc s
s = us("xhello").delete_prefix("x"); s["ell"] = acc; enc s
s = us("hello"); s.bytesplice(0, 1, acc); enc s
s = us("hello"); s[/h/] = acc; enc s
s = us(" hello ").strip; s[0] = "j"; enc s
# String#replace takes the argument's encoding; an append through StringIO too
s = us(" hello ").strip; s.replace("zz"); enc s
s = us("hello"); s.replace(us("q")); enc s
s = [us(" hello ").strip, 1][ARGV.size]; s.replace("zz"); enc s
s = us(" hello ").strip; io = StringIO.new(s, "a"); io << acc; enc s; enc io.string
s = us("hello"); io = StringIO.new(s, "a"); io.puts(acc); enc s
s = us(" hello ").strip; io = StringIO.new(s, "a"); io << "x"; enc s
# a US-ASCII operand, and a BINARY one through StringIO, leave the name as it is
hi = us("\xff")
w = us("abc"); w[0] = hi; enc w
w = us("abc"); w.insert(1, hi); enc w
w = us("abc"); w["a"] = hi; enc w
w = us("abc"); w.bytesplice(0, 1, hi); enc w
w = us("abc"); w.bytesplice(0, 1, hi, 0, 1); enc w
[hi, "\xff".b].each do |v|
  w = us("abc"); io = StringIO.new(w, "a"); io << v; enc w
  w = us("abc"); io = StringIO.new(w, "a"); io.write(v); enc w
  w = us("abc"); io = StringIO.new(w, "a"); io.puts(v); enc w
  w = us("abc"); io = StringIO.new(w, "a"); io.print(v); enc w
  w = us("abc"); io = StringIO.new(w, "a"); io.puts([v]); enc w
  w = us("abc"); io = StringIO.new(w, "a"); io.putc(v); enc w
end
w = us("abc"); io = StringIO.new(w, "a"); io.putc(233); enc w
