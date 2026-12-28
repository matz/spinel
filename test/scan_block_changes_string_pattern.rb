# String#scan with a String pattern and a block: each turn searches for the pattern as it is then in the String as it is then
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
t("gone") { pat = +"a"; r = []; "xabya".scan(pat) { |m| r << m; pat.replace("q") }; r }
t("gone md") { pat = +"a"; "xaby".scan(pat) { pat.replace("q") }; $~ }
t("moves") { pat = +"a"; r = []; "xabyb".scan(pat) { |m| r << m; pat.replace("b") }; [r, $~ && $~[0], $~ && $~.pre_match] }
t("moves inside md") { pat = +"a"; r = []; "xabyb".scan(pat) { |m| r << [m, $~[0], $~.begin(0)]; pat.replace("b") }; r }
t("same") { pat = +"a"; "xabya".scan(pat) { pat.replace("a") }; [$~[0], $~.pre_match] }
t("longer") { pat = +"a"; r = []; "aababab".scan(pat) { |m| r << m; pat << "b" if pat.size < 2 }; r }
t("value") { pat = +"a"; r = []; v = "xabyb".scan(pat) { |m| r << m; pat.replace("b") }; [v, r] }
t("rebound") { pat = +"a"; r = []; "xabya".scan(pat) { |m| r << m; pat = "b" }; r }
t("in a method") { def mth(s, pat) = (r = []; s.scan(pat) { |m| r << m; pat.replace("b") }; r); mth("xabyb", +"a") }
t("subject upcase") { s = +"abcabc"; r = []; s.scan("a") { |m| r << m; s.upcase! }; [r, s] }
t("subject swap") { s = +"abcabc"; r = []; s.scan("a") { |m| r << m; s[3] = "z" }; [r, s] }
t("subject longer") { s = +"abcabc"; r = []; s.scan("a") { |m| r << m; s << "a" } }
t("subject encoding") { s = +"éaéa"; r = []; s.scan("a") { |m| r << m; s.force_encoding("BINARY") }; [r, $~.pre_match.encoding, $~.begin(0)] }
t("pattern encoding") { pat = +"a"; r = []; "éaéa".scan(pat) { |m| r << m; pat.force_encoding("BINARY") }; r }
t("empty") { pat = +""; r = []; "aéb".scan(pat) { |m| r << m }; r.size }
t("empty later") { pat = +"a"; r = []; "aéb".scan(pat) { |m| r << m; pat.clear }; r }
t("mutate match") { r = []; "abab".scan("a") { |m| m << "!"; r << m }; r }
t("break") { "abab".scan("b") { |m| break m * 2 } }
t("next") { r = []; "abab".scan("b") { |m| next if r.size > 0; r << m }; r }
t("no param") { n = 0; "abab".scan("b") { n += 1 }; n }
t("two params") { r = []; "abab".scan("b") { |a, b| r << [a, b] }; r }
t("nested") { r = []; "abab".scan("a") { |a| "xy".scan("x") { |b| r << a + b } }; [r, $~[0]] }
t("inner match") { "abab".scan("a") { "zz" =~ /z/ }; [$~[0], $~.begin(0)] }
t("none") { "abab" =~ /b/; "abab".scan("z") { }; $~ }
t("nil pattern") { pat = [nil, "a"][0]; "ab".scan(pat) { } }
t("numbered") { r = []; "abab".scan("a") { r << _1 }; r }
t("it") { r = []; "abab".scan("a") { r << it }; r }
t("frozen subject") { "abab".freeze.scan("a") { |m| m }.frozen? }
t("encodings") { "aé".scan("\xC3".b) { } }
t("binary subject") { r = []; "a\xFFa".b.scan("a") { |m| r << m.encoding }; r }
def boxed(x) = [x, 1][0]
t("boxed subject, moves") { s = boxed(+"xabyb"); pat = +"a"; r = []; s.scan(pat) { |m| r << m; pat.replace("b") }; [r, $~.begin(0)] }
t("boxed subject, swap") { s = boxed(+"abcabc"); r = []; s.scan("a") { |m| r << m; s[3] = "z" }; r }
t("boxed subject, longer") { s = boxed(+"abcabc"); s.scan("a") { s << "a" } }
t("boxed subject, match") { r = []; boxed("abab").scan("b") { r << $~.pre_match }; r }
t("boxed subject, value") { v = boxed("abab").scan("b") { |m| m << "!" }; v }
class Pat
  def initialize(s) = @s = s
  def to_str = @s
end
t("to_str pattern") { s = +"a"; r = []; "xabyb".scan(Pat.new(s)) { |m| r << m; s.replace("b") }; r }
t("boxed subject, to_str pattern") { s = +"a"; r = []; boxed("xabyb").scan(Pat.new(s)) { |m| r << [m, $~.begin(0)]; s.replace("b") }; r }
t("wrong pattern") { boxed("ab").scan(3) { } }
t("subject cleared") { s = +"abab"; s.scan("a") { s.clear } }
t("subject rebound") { s = +"abab"; r = []; s.scan("a") { |m| r << m; s = "zz" }; r }
t("alias of the subject") { s = +"abab"; u = s; s.scan("a") { u << "c" } }
t("break after a change") { s = +"abab"; s.scan("a") { s << "c"; break }; s }
t("many") { s = "ab" * 3000; n = 0; s.scan("a") { |m| n += (m + "x" * 20).size }; n }
def yielder(s) = s.scan("b") { |m| yield m }
t("yield") { r = []; yielder("abab") { |m| r << m }; r }
t("binary pattern later") { pat = +"a"; "aéaé".scan(pat) { pat.replace("é"); pat.force_encoding("BINARY") } }
t("binary ascii later") { pat = +"a"; r = []; "aéaé".scan(pat) { |m| r << m; pat.force_encoding("BINARY") }; r }
t("broken later") { pat = +"a"; r = []; "aéaé".scan(pat) { |m| r << m; pat.replace("\xA9") }; [r, $~] }
t("boxed binary later") { pat = +"a"; "aéaé".scan(boxed(pat)) { pat.replace("é"); pat.force_encoding("BINARY") } }
t("boxed broken later") { pat = +"a"; r = []; "aéaé".scan(boxed(pat)) { |m| r << m; pat.replace("\xA9") }; [r, $~] }
t("subject binary later") { s = +"éaéa"; r = []; s.scan("é") { |m| r << m; s.force_encoding("BINARY") }; r }
t("subject broken later") { s = +"aéaa"; r = []; s.scan("a") { |m| r << m; s.setbyte(1, 0xff) }; [r, $~.pre_match.bytesize] }
t("broken both") { s = +"xéxé"; pat = +"x"; r = []; s.scan(pat) { |m| r << m; pat.replace("\xC3") }; r }
t("binary both later") { s = +"aéaé"; pat = +"a"; r = []; s.scan(pat) { |m| r << m; s.force_encoding("BINARY"); pat.replace("\xA9".b) }; r }
t("inner match, large") { s = "ab" * 200; r = 0; s.scan("a") { "zz" =~ /z/; r += 1 }; [r, $~.begin(0)] }
t("regexp, inner match, change") { s = +"abab"; r = []; s.scan(/a/) { r << $~.pre_match; "zz" =~ /z/; s[1] = "c" }; [r, $~.pre_match] }
