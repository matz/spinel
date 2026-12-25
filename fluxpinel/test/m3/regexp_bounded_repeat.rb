# A bounded repeat that fails takes a number of steps in proportion to its
# bound: here a name of up to 127 characters, as in the pattern of a MIME type
# under an atomic group.
name = "[a-zA-Z0-9][a-zA-Z0-9.+-]{0,126}"
value = "(?:#{name}|\"[^\"\r\\\\]*\")"
mime = /\A(?:\*\/\*|#{name}\/(?:\*|#{name})(?>\s*;\s*#{name}(?:=#{value})?)*\s*)\z/
["text/html", "text/html; charset=utf-8", "text/html; a=\"b c\"; d", "*/*", "text", "image png", "text/html;",
 "a" * 200, "text/plain; " + "a=b;" * 30 + "!", "text/#{"a" * 127}; #{"b" * 127}", "text/#{"a" * 128}",
 "text/html" + " ;0" * 18 + ";"].each { |s| p mime.match?(s) }

subs = ["", "a", "aa", "aaa", "aaaaa", "ab", "aabb", "ababab", "abcabcabc", "xaay"]
[/a{0,2}/, /a{1,3}/, /a{1,3}?/, /a{0,2}?b/, /(a|b){0,3}/, /(ab){1,2}/, /(a?){0,3}/, /(a?){2,3}b/, /(a{1,2}){1,2}/,
 /(?:a{0,2}b){0,2}/, /(a{2,3}){2}/, /(a|ab)(b|a){0,2}?\z/, /(?>a{0,3})a/, /a{1,3}+a/, /(?=a{1,2}b)a/,
 /(?<x>a){0,2}\k<x>/, /(abc){0,2}\z/, /\Aa{0,3}\z/, /(a){0,2}(a){0,2}\z/, /(?:a{0,1}){0,3}b/,
 /((a)|b){1,3}/].each do |r|
  p [r, subs.map { |s| (m = r.match(s)) && [m[0], *m.captures, m.begin(0)] }]
end
