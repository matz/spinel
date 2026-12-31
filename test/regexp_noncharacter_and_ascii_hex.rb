s = "0aFG９Ａ\uFDCF\uFDD0\uFDEF\uFDF0\uFFFD\uFFFE\uFFFF\u{1FFFE 1FFFF 10FFFF}"
p s.scan(/\p{ASCII_Hex_Digit}/), s.scan(/\p{AHex}/)
p s.scan(/\p{Noncharacter_Code_Point}/).map(&:ord)
p s.scan(/[\p{NChar}\p{AHex}]/).map(&:ord)
p s.scan(/\P{n-char}/).map(&:ord)
%w[NChar AHex].each do |name|
  p s.scan(Regexp.new("\\p{#{name}}")).map(&:ord)
end
