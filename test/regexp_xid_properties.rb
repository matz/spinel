# \p{XID_Start} and \p{XID_Continue}, checked at the codepoints where they
# differ from the general categories
points = [0x24, 0x30, 0x41, 0x5F, 0x61, 0xB7, 0x37A, 0x387, 0x3B1, 0x0E33, 0x0EB3,
          0x1369, 0x1885, 0x19DA, 0x200C, 0x2118, 0x212E, 0x2E2F, 0x3000, 0x30FB,
          0x4E00, 0xFC5E, 0xFC64, 0xFDFA, 0xFE70, 0xFE71, 0xFF65, 0xFF9E, 0x1D7CE, 0x1F600]
def show(re, points) = p(points.select { |c| re.match?(c.chr(Encoding::UTF_8)) })
show(/\p{XID_Start}/, points)
show(/\p{XID_Continue}/, points)
show(/\P{XID_Start}/, points)
show(/\p{^XID_Continue}/, points)
show(/[\p{XID_Start}_]/, points)
show(/[^\p{XID_Continue}]/, points)
show(/[\P{xid start}]/, points)
show(/\p{xidcontinue}/i, points)
p "_a1 b_2 $x".scan(/\p{XID_Start}\p{XID_Continue}*/)
p "αβ1·γ".match?(/\A\p{XID_Start}\p{XID_Continue}+\z/)
p Regexp.new("\\p{XID_Start}+") =~ "1 2 héllo"

# the count over the codepoints below U+30000
[/\p{XID_Start}/, /\p{XID_Continue}/].each do |re|
  n = 0
  (0...0x30000).each { |c| n += 1 if (c < 0xD800 || c > 0xDFFF) && re.match?(c.chr(Encoding::UTF_8)) }
  p n
end
