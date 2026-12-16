# /i folds a character whose full case folding spells several characters
# (U+00DF to "ss", U+FB01 to "fi", U+1FB3 to "αι") as CRuby does: /ss/i
# matches "ß" and /ß/i matches "SS", within a longer literal, a group, under
# /x and with a quantifier on the folding character itself.
[["ß", /ss/i], ["ss", /ß/i], ["SS", /ß/i], ["ẞ", /ss/i], ["xSsy", /ß/i], ["ß", /s/i], ["ß", /s+/i], ["ß", /[ß]/i], ["ß", /(s)(s)/i], ["ß", /sS/i], ["ﬁ", /fi/i], ["fi", /ﬁ/i], ["ﬃ", /ffi/i], ["ŉ", /ʼn/i], ["İ", /i̇/i], ["ss", /ẞ/i], ["aßb", /ass/i], ["ßs", /sss/i], ["sß", /sss/i], ["ss", /ß/i], ["ß", /st/i], ["ǰ", /ǰ/i], ["ΐ", /ΐ/i], ["ﬀ", /f+/i], ["Straße", /STRASSE/i], ["STRASSE", /straße/i], ["ß", /ẞ/i], ["ẞ", /ß/i], ["ssss", /ß+/i], ["ßß", /ß+/i], ["ss", /ß?ss/i], ["xß", /(?<=x)ss/i], ["ß", /ss$/i], ["fﬁ", /fffi/i], ["ﬀi", /ffi/i], ["fﬃ", /fffi/i], ["ss", /s(?i:s)/], ["ß", /ß/], ["SS", /straSSe|ss/i], ["ﬆ", /st/i], ["ﬅ", /ST/i], ["ᾳ", /αι/i], ["αι", /ᾳ/i], ["ΑΙ", /ᾼ/i], ["ß", /s s/ix], ["xßy", /x(?:ss)y/i], ["ß", /\x73s/i]].each { |s, r| m = s.match(r); p [s, r, m && [m.begin(0), m[0]]] }
p "Straße und STRASSE".scan(/strasse/i)
p "MASSE Maße".gsub(/maße/i, "*")
p "ﬃ ffi FFI".scan(/ffi/i)
p "Fuß FUSS fuss".split(/fuß/i)
p ("ß" =~ /\Ass\z/i), ("ss" =~ /\Aß\z/i), ("ß" =~ /\As\z/i)
p "xßy"[/x(ss)y/i, 1], "xssy"[/x(ß)y/i, 1]
p "ß".match?(/ss/), "ss".match?(/ß/)
p "ss" =~ /ß/i, "SS" =~ /x?\u{1E9E}/i, "ﬁ" =~ /fi/i
p "ß" =~ /(?<=x)ss/i, "xß" =~ /(?<=x)ss/i
