# frozen_string_literal: true
require_relative 'string_copies'

p Copies.getmem(+"a\0b")
text = +"h\u00e9llo"
[[0, 2], [1, 3], [-2, 2], [-5, 5], [-6, 1], [5, 1], [6, 1], [1, -1], [1, 0], [3, 100]].each do |beg, len|
  part = Copies.substr(text, beg, len)
  p [beg, len, part, part&.encoding.to_s]
end
bytes = "h\u00e9llo".b
p Copies.substr(bytes, 1, 2)
p Copies.substr(bytes, 1, 2).encoding.to_s
part = Copies.substr(text, 0, 2)
part << "?"
p [part, part.frozen?, text]

to = +"old"
same = Copies.replace(to, "n\u00e9w\0x")
p [to, to.bytesize, to.encoding.to_s, same.equal?(to)]
Copies.replace(to, "raw\xff".b)
p [to, to.encoding.to_s]
Copies.replace(to, "a much longer String than the one before it, past the inline room" * 3)
p to.bytesize
p Copies.replace(to, to).equal?(to)
p to.bytesize
begin
  Copies.replace("frozen", "x")
rescue FrozenError => e
  p e.class
end

source = "d\u00fcp".b
copy = Copies.dup_of(source)
p [copy, copy.encoding.to_s, copy.frozen?, copy.equal?(source)]
copy << "!"
p [source, copy]

p Copies.static_utf8
word = Copies.interned(+"word")
p [word, word.frozen?, word.encoding.to_s]
word = Copies.interned_binary(+"w\u00f6rd")
p [word, word.frozen?, word.encoding.to_s]

marked = +"\u00e9"
p Copies.set_binary(marked)
p [marked, marked.encoding.to_s]
p Copies.ascii_only(+"plain")
p Copies.ascii_only(+"pl\u00e9")
p Copies.moved

["", "a\0b", "caf\u00e9", "a\0\u00e9", "abc".b, "\xff".b, +"\xff"].each do |text|
  p Copies.ascii_flags(text)
end

[+"a", "s".b, +"日", "\xff".b].each do |start|
  [true, false].each do |binary|
    to = start.dup
    result = Copies.enc_cat(to, "a\x00é", binary)
    p [to.equal?(result), to.bytes, to.encoding.name]
  rescue Encoding::CompatibilityError => e
    p [e.class, to.bytes]
  end
end
to = +"abc"
p Copies.enc_cat(to, to, false)
p Copies.enc_cat(+"abc", "", false)
begin
  Copies.enc_cat("abc".freeze, "d", false)
rescue FrozenError => e
  p e.class
end
