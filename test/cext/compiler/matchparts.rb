require_relative "matchparts"
m = /(b)(c)?/.match("abx")
[0, 1, 2, 3, -1, -2, -3, -9].each { |i| p MatchParts.capture(m, i) }
p MatchParts.capture(nil, 0)
p MatchParts.parts(m), MatchParts.parts(nil)
p MatchParts.parts(/(b)(c)?/.match("abcd"))
p MatchParts.parts(/b/.match("abc"))
p MatchParts.parts(/(b)?x/.match("x"))
p MatchParts.parts(/(日)()/.match("前日後"))
p MatchParts.parts(/(\x00)/.match("a\x00b"))
bytes = MatchParts.parts(/(b)/n.match("\xffb\x80".b))
p bytes.map(&:bytes), bytes.map { |s| s.encoding.name }
