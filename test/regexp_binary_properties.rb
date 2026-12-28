# The binary properties Alphabetic, Uppercase, Lowercase and White_Space, which
# hold what the POSIX names hold; Any and Assigned; and ID_Start and
# ID_Continue, which hold a few characters XID_Start and XID_Continue do not.
points = [0x0A, 0x20, 0x24, 0x30, 0x41, 0x5F, 0x61, 0x85, 0xAA, 0xB7, 0xC9, 0xE9, 0x0345,
          0x0378, 0x037A, 0x0E33, 0x1885, 0x2003, 0x200B, 0x2118, 0x2160, 0x2170, 0x24D0,
          0x2E2F, 0x3000, 0x309B, 0x309C, 0x3042, 0x4E00, 0xE000, 0xFC5E, 0xFDFA, 0xFE70,
          0xFFFF, 0x1F600, 0x10FFFF]
def show(re, points) = puts(points.select { |c| re.match?(c.chr(Encoding::UTF_8)) }.map { |c| c.to_s(16) }.join(" "))
show(/\p{Alphabetic}/, points)
show(/\p{Uppercase}/, points)
show(/\p{Lowercase}/, points)
show(/\p{White_Space}/, points)
show(/\p{Any}/, points)
show(/\p{Assigned}/, points)
show(/\p{ID_Start}/, points)
show(/\p{ID_Continue}/, points)

# negated, inside a class, and under /i
show(/\P{Alphabetic}/, points)
show(/\p{^White_Space}/, points)
show(/\P{Any}/, points)
show(/[\P{Assigned}]/, points)
show(/[^\p{ID_Continue}]/, points)
show(/[\p{Uppercase}\p{White_Space}_]/, points)
p "a\u03B1 1_".scan(/\p{Uppercase}/i)
show(/[\p{Alphabetic}&&[^\p{Lowercase}]]/, points)

# the name is read without regard to case, '_', '-' and ' '; the short names
p "a b".match?(/\p{white space}/), "a b".match?(/\p{WSpace}/), "a".match?(/\p{ALPHABETIC}/)
p "\u309B".match?(/\p{IDS}/), "\u309B".match?(/\p{XIDS}/), "\u309B".match?(/\p{IDC}/), "\u309B".match?(/\p{XIDC}/)

# the other spelling of a POSIX name holds the same characters
same = true
(0...0x20000).each do |c|
  next if c >= 0xD800 && c <= 0xDFFF
  s = c.chr(Encoding::UTF_8)
  same = false if /\p{Alphabetic}/.match?(s) != /\p{Alpha}/.match?(s)
  same = false if /\p{Uppercase}/.match?(s) != /\p{Upper}/.match?(s)
  same = false if /\p{Lowercase}/.match?(s) != /\p{Lower}/.match?(s)
  same = false if /\p{White_Space}/.match?(s) != /\p{Space}/.match?(s)
  same = false if /\p{Assigned}/.match?(s) == /\p{Cn}/.match?(s)
  same = false unless /\p{Any}/.match?(s)
end
p same

# as they are met: trimming Unicode white space, a mention, an identifier
p "\u3000 a\u3000b\u00A0\n".gsub(/\A\p{White_Space}+|\p{White_Space}+\z/, "")
p "hi @\u00E9mile_1, @\u5C71\u7530!".scan(/@([\p{Alphabetic}\p{M}\p{Nd}_]+)/)
p "let \u03B1\u03B2 = $x1 + 2y".scan(/[\p{ID_Start}$_][\p{ID_Continue}$]*/)
p Regexp.new("\\p{Any}+")

# a property's name only: no bracket has it
begin
  Regexp.new("[[:alphabetic:]]")
rescue RegexpError => e
  p e.class
end
