# with_index on a gsub or gsub! Enumerator: a write under a nested walk, an
# empty match in a multibyte or binary receiver, `$~` after a `\K` match, and
# an offset expression that changes the receiver.

# a write of a long receiver raises, also when the block walks the receiver
# again after the write
s = +("a" * 700)
begin
  s.gsub(/./).with_index do |m, i|
    if i == 0
      s.setbyte(699, 98)
      s.gsub(/a/).with_index { |n, j| n }
    end
    m
  end
  puts "no error"
rescue RuntimeError => e
  p e.message
end
# a nested walk that writes nothing leaves the outer walk alone
s = +("a" * 700)
r = s.gsub(/a/).with_index { |m, i| s.gsub(/a/).with_index { |n, j| n }; i < 2 ? "b" : m }
p r.size, r[0, 4]

# an empty match steps over one character
r = "é".gsub("").with_index { |m, i| i.to_s }
p r, r.bytes, r.valid_encoding?
r = "aé日b".gsub("").with_index { |m, i| i.to_s }
p r, r.valid_encoding?
p "abc".gsub("").with_index { |m, i| i.to_s }
p "".gsub("").with_index { |m, i| i.to_s }
p "é日".gsub(//).with_index(1) { |m, i| i.to_s }
s = +"é日"
p s.gsub!("").with_index { |m, i| "-" }, s
# and over one byte of a binary receiver
b = "\xC3\xA9".b
r = b.gsub("").with_index { |m, i| i.to_s }
p r.bytes, r.encoding
r = b.gsub(//n).with_index { |m, i| i.to_s }
p r.bytes, r.encoding

# the bytes of a binary receiver between the matches
b = "x\xC3y\xA9z".b
r = b.gsub(/[xyz]/).with_index { |m, i| i.to_s }
p r.bytes, r.encoding
r = b.gsub("y").with_index { |m, i| i.to_s }
p r.bytes, r.encoding
begin
  b.gsub("y").with_index { |m, i| "é" }
  puts "no error"
rescue Encoding::CompatibilityError => e
  p e.message
end
r = "xyz".b.gsub("y").with_index { |m, i| "é" }
p r, r.encoding

# `$~` is the last substitution's match where the pattern has `\K`
p "ab".gsub(/a\Kb/).with_index { |m, i| /z/.match("z"); "x" }
p $~[0], $~.pre_match, $~.begin(0)
p "ab".gsub(/a\Kb/).with_index { |m, i| /q/.match("z"); "x" }
p $~[0]
p "xab ab".gsub(/a\Kb/).with_index { |m, i| /q/ =~ "q"; i.to_s }
p $~[0], $~.begin(0)
p "aaa".gsub(/\K/).with_index { |m, i| /q/ =~ "q"; i.to_s }
p $~[0], $~.begin(0)

# the offset is evaluated before the walk starts
s = +"a"
p s.gsub(/a/).with_index((s << "a"; 0)) { |m, i| i.to_s }
s = +"a"
p s.gsub!("a").with_index((s << "ba"; 3)) { |m, i| i.to_s }, s
a = [1]
p a.map.with_index((a << 3; 10)) { |x, i| [x, i] }
