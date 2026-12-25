# An append to StringIO#string where some StringIO of the program holds no
# String: the nil test ahead of the append holds the handle the append takes.
require "stringio"
def direct_append
  io = StringIO.new
  io.string << "q"
  io.string.concat("z")
  io.string.upcase!
  io.write("r") if io.string.empty?
  p io.string
end
def open_block
  s = +"ab"
  keep = nil
  StringIO.open(s) { |io| keep = io; io.write("Z") }
  p s, keep.string
  begin; keep.string << "x"; rescue NoMethodError => e; puts e.message; end
  begin; keep.string.upcase!; rescue NoMethodError => e; puts e.message; end
end
direct_append; open_block
