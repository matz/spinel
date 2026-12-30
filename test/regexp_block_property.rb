p "a\u{FE0F}b\u{E0101}c".scan(/[\p{In Variation Selectors}\p{In_Variation_Selectors_Supplement}]/).map(&:ord)
p "x\u2190\u21FF\u2200".scan(/\p{In_Arrows}/).map(&:ord), "\u2190".match?(/\P{InArrows}/)
p "aé".scan(/\p{In_Basic_Latin}/), "aé".scan(/\p{^in-basic-latin}/)
p "aé".scan(/[\p{InBasicLatin}&&\p{L}]/)
p "\u0378".match?(/\p{In_Greek_and_Coptic}/)
p "\u{2FE0 2FF0 10FFFF}".scan(/\p{In_No_Block}/).map(&:ord)
p "\u{11AB0}".match?(/\p{In_Unified_Canadian_Aboriginal_Syllabics_Extended_A}/)
p "\u{10FFFF}".match?(/\p{In_Supplementary_Private_Use_Area_B}/)
name = "In_Arrows"
p Regexp.new("\\p{#{name}}").match?("\u2190")
begin
  Regexp.new("\\p{In_Nowhere}")
rescue RegexpError
  puts "RegexpError"
end
