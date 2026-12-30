p ("a".."e").map { |s| s << "!" }
p (:a...:e).map { |s| s }
p ("08".."11").to_a, ("08".."11").map { |s| s }
p ("é".."ë").map { |s| s }
p ("e".."a").map { |s| s }
["bk", "bl", "bm"].each do |last|
  xs = ("a"..last).map { |s| s }
  p xs.length, xs.last
end
p ("a".."zzzzzzzzz").each { |s| break s if s == "cc" }
p ("a"..).each { |s| break s if s == "ac" }
p ("a".."c").each { |s| s }
p ("Z".."b").map { |s| s }
p (:Z..:b).map { |s| s }
p ("A".."\x7f").map { |s| s }.size
p ("@".."\x7f").map { |s| s }.size
p ("?".."\x7f").map { |s| s }.size
p (" ".."~").map { |s| s }.size
