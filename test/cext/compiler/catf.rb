require_relative "catf"
p Catf.render("ab").bytes
p Catf.render("é").encoding.name, Catf.render("é").bytes
p Catf.render("x").encoding.name, Catf.render("é".b).encoding.name
begin
  Catf.render("a\0b")
rescue ArgumentError => e
  p e.message
end
s = +"prefix"
p Catf.append(s, "abc").equal?(s), s, s.encoding.name
begin
  Catf.append("".freeze, "frozen")
rescue FrozenError => e
  p e.class
end
p Catf.append(+"", "é").encoding.name

# a value that is not ASCII sets the encoding of ASCII text before it
texts = ["ab", "", "é", "é".b, "\xff".b, "q".encode("US-ASCII"), "".b, "pre".b]
texts.each do |first|
  texts.each do |second|
    [Catf.pair(first, second), Catf.catf(first.dup, second), Catf.vcatf(first.dup, second)].each do |text|
      puts "#{first.inspect} #{second.inspect} #{text.encoding.name} #{text.bytes}"
    end
  end
end

# two values in one call: CRuby keeps the 7-bit mark of the text before the first
texts.each do |dst|
  texts.each do |first|
    texts.each do |second|
      [Catf.catf2(dst.dup, first, second), Catf.catf_bytes(dst.dup, first, second)].each do |text|
        puts "#{dst.inspect} #{first.inspect} #{second.inspect} #{text.encoding.name} #{text.bytes}"
      end
    end
  end
end

# a frozen destination raises before a to_s runs
class Loud
  def to_s = (puts "to_s"; "loud")
end
[Loud.new, "a\0b"].each do |value|
  [-> { Catf.catf("".freeze, value) }, -> { Catf.vcatf("".freeze, value) }].each do |call|
    call.call
  rescue => e
    p e.class
  end
end

# numbers, pointers and fields as CRuby's own printf has them
["%f", "%.0f", "%.1f", "%.2f", "%+08.2f", "%-9.3f|", "% .1e", "%E", "%g", "%.3g", "%#G", "%a", "%.3a", "%012f", "%.600f"].each do |format|
  [0.0, -0.0, 2.345, -2.675, 30.05, 0.125, 1e300, 1e-310, Float::INFINITY, -Float::INFINITY, Float::NAN].each do |value|
    puts "#{format} #{value} #{Catf.format_real(format, value)}"
  end
end
["%d", "%+05d", "%-6d|", "%.3d", "%x", "%#x", "%#.0o", "%hhd", "%hhx", "%hu", "%c", "%05c", "%700d"].each do |format|
  [0, 65, 200, -1].each { |value| p [format, value, Catf.format_int(format, value)] }
end
["%p", "%22p", "%-22p|", "%022p"].each { |format| [0, 255].each { |value| p Catf.format_pointer(format, value) } }
["%s", "%+s", "%+.2s", "%06s", "%-6s|", "%.600s", "%600s"].each { |format| ["", "abc", "y" * 700].each { |value| p Catf.format_text(format, value) } }
["% li\v", "% .0li\v", "% 9li\v", "%+li\v"].each { |format| ["a\0b", "a\n\"é", "é", nil].each { |value| p Catf.format_value(format, value) } }

# the text so far is freed where a to_s or a bad directive raises
class RaisingText
  def to_s = raise("no text")
end
def resident_megabytes = `ps -o rss= -p #{$$}`.to_i / 1024
before = resident_megabytes
raised = 0
400.times do
  Catf.wide_value(RaisingText.new)
rescue RuntimeError
  raised += 1
end
400.times do
  Catf.wide_bad
rescue ArgumentError
  nil
end
p raised, resident_megabytes - before < 500
