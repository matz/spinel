# StringIO's each_line / each / each_char / each_byte / each_codepoint
# without a block answer an Enumerator over the rest of the stream, as
# CRuby's do (they raised LocalJumpError: no block given (yield)).
require "stringio"

io = StringIO.new(+"añb\nxy\n")
e = io.each_codepoint
p e.class
p e.to_a
io.rewind
p io.each_char.to_a
io.rewind
p io.each_byte.to_a
io.rewind
p io.each_line.to_a
io.rewind
p io.each_line(2).to_a
io.rewind
p io.each_line("b").to_a
io.rewind
p io.each_line(chomp: true).to_a
io.rewind
p io.each.map(&:upcase)

# lazily: next reads from where the stream is
io = StringIO.new(+"pq\nr\n")
io.getc
c = io.each_char
p c.next, c.next
p io.each_line.next

# through a receiver of more than one type
x = [StringIO.new(+"s\nt\n"), 1].first
p x.each_line.to_a

# each_codepoint from inside a multibyte character raises
io = StringIO.new(+"∂φ")
enum = io.each_codepoint
io.pos = 1
begin
  enum.first
rescue ArgumentError => e
  p e.message
end
io = StringIO.new("añ".b)
p io.each_codepoint.to_a
