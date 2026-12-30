s = "1#*a\u200D\u20E3\uFE0F\u{1F44D 1F3FA 1F3FB 1F3FD 1F3FF 1F400 1F600 1F9B0 E007F}"
p s.scan(/\p{EMod}/).map(&:ord), s.scan(/\p{Emoji_Modifier_Base}/).map(&:ord)
p s.scan(/\p{Emoji_Component}/).map(&:ord)
p s.scan(/\p{EPres}/) == s.scan(/\p{Emoji_Presentation}/)
p s.scan(/\p{ExtPict}/) == s.scan(/\p{Extended_Pictographic}/)
p s.scan(/[\p{EBase}\p{emoji modifier}]/).map(&:ord)
p s.scan(/\P{EComp}/).map(&:ord)
%w[EMod EBase EComp].each do |name|
  p s.scan(Regexp.new("\\p{#{name}}")).map(&:ord)
end
