require "tmpdir"
# each_byte / each_codepoint whose block parameter the block sets to nil:
# the parameter's slot holds its nil (an oint), and each step stores the
# byte or codepoint into it as one, on a String and on a receiver that is
# a String or a File by turns.
def count(src)
  n = 0
  src.each_byte do |b|
    b = nil if b == 0
    n += 1 if b && b > 96
  end
  n
end
p count("ab\0c")
path = File.join(Dir.tmpdir, "each_byte_block_param_holds_nil_#{Process.pid}.txt")
File.write(path, "xy\0Z")
File.open(path) { |f| p count(f) }
File.delete(path)

def letters(s)
  n = 0
  s.each_byte do |b|
    b = nil if b == 32
    n += 1 if b
  end
  n
end
p letters("a b c")

def codes(src)
  out = []
  src.each_codepoint do |c|
    c = nil if c == 98
    out << (c || -1)
  end
  out
end
p codes("abc")
