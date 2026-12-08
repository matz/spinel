p "a۩b".match(/\p{Arabic}/).to_a
p "松本行弘 Ruby".match(/\p{Han}+/u).to_a
p "ルビー ひらがな".match(/\p{Hiragana}+/).to_a
p "ルビー ひらがな".match(/\p{Katakana}+/).to_a
p "루비(Ruby)".match(/\p{Hangul}+/u).to_a
p "abc ひら" =~ /\p{Hira}/, "x" =~ /\p{Latn}/, "1" =~ /\p{Common}/, "1" =~ /\p{Zyyy}/
p "͸" =~ /\p{Unknown}/, "̀" =~ /\p{Inherited}/, "a" =~ /\p{^Latin}/, "a" =~ /\P{Latin}/
p "Ωmega" =~ /[\p{Greek}]/, "abcΩ".scan(/[^\p{Latin}]/), "ǅ" =~ /\p{latin}/i
p "Привет".match(/\p{Cyrillic}+/).to_a, "שלום" =~ /\p{Hebrew}/, "ไทย" =~ /\p{Thai}/
r = Regexp.new("\\p{" + "Han" + "}+")
p r.match("x漢字y").to_a
