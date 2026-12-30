require_relative "strlength"
["", "abc", "héllo 日本", "é\0日", "a\xffb".b, "日本".b].each do |s|
  p StrLength.lengths(s)
  p (0..s.length).map { |i| StrLength.offset(s, i) }
end
p StrLength.offset("héllo 日本", 9)
