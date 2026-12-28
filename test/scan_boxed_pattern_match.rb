# In the block of a scan whose pattern only the run time knows, `$~` is that turn's match, and
# the String is searched as the block left it.
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Pt; def initialize(s) = @s = s; def to_str = @s; end
t("begin") { r = []; ["l", /l/, /(l)(.)/].each { |q| "hello".scan(q) { r << $~.begin(0) } }; r }
t("pre post") { r = []; ["l", /l/].each { |q| "hello".scan(q) { r << [$`, $', $&] } }; r }
t("groups") { r = []; [/(l)(.)/, "l"].each { |q| "hello".scan(q) { |a, b| r << [a, b, $1, $2] } }; r }
t("one param") { r = []; [/(l)(.)/, "l", /o/].each { |q| "hello".scan(q) { |a| r << a } }; r }
t("after") { r = []; ["l", /l/, "z", /z/].each { |q| "hello".scan(q) { "ab" =~ /b/ }; r << ($~ && $~.begin(0)) }; r }
t("kept") { r = []; ["l", /l/].each { |q| o = nil; "hello".scan(q) { o = $~; "ok".match(/./) }; r << o[0] << $~[0] }; r }
t("empty") { r = []; ["", //].each { |q| "abé".scan(q) { r << $~.begin(0) } }; r }
t("upcase") { r = []; ["l", /l/].each { |q| s = +"hello l"; s.scan(q) { |m| r << m; s.upcase! }; r << s }; r }
t("grow") { ["l", 1].each { |q| s = +"hello l"; s.scan(q) { s << "x" } } }
t("grow re") { [/l/, 1].each { |q| s = +"hello l"; s.scan(q) { s << "x" } } }
t("self") { s = +"hello"; ["l", /l/].map { |q| s.scan(q) { }.equal?(s) } }
t("break") { ["l", /l/].map { |q| "hello".scan(q) { |m| break m * 2 } } }
t("next") { r = []; ["l", /l/].each { |q| "hello".scan(q) { |m| next if $~.begin(0) == 2; r << m } }; r }
t("to_str") { r = []; [Pt.new("l"), "o"].each { |q| "hello".scan(q) { |m| r << [m, $~.begin(0)] } }; r }
t("nil") { [nil, "l"].each { |q| "hello".scan(q) { } } }
t("int") { [3, "l"].each { |q| "hello".scan(q) { } } }
t("sym") { [:l, "l"].each { |q| "hello".scan(q) { } } }
t("boxed recv") { r = []; ["hello", 1].first(1).each { |s| ["l", /l/].each { |q| s.scan(q) { r << $~.begin(0) } } }; r }
t("boxed recv str") { r = []; ["hello", 1].first(1).each { |s| s.scan("l") { r << $~.begin(0) } }; r }
t("re var") { r = []; q = Regexp.new("l(.)"); "hello".scan(q) { r << [$~.begin(0), $1] }; r }
t("re var kept") { q = Regexp.new("l"); "hello".scan(q) { "ab" =~ /b/ }; $~.begin(0) }
t("re var up") { r = []; q = Regexp.new("l"); s = +"hello l"; s.scan(q) { |m| r << $~[0]; s.upcase! }; r }
t("str var") { r = []; q = "l" + ""; "hello".scan(q) { r << $~.begin(0) }; r }
t("binary") { r = []; ["\xFF".b, 1].first(1).each { |q| "a\xFFb\xFF".b.scan(q) { |m| r << [m, $~.begin(0)] } }; r }
t("nested") { r = []; ["l", /l/].each { |q| "hello".scan(q) { "xlyl".scan(q) { r << $~.begin(0) }; r << $~.begin(0) } }; r }
t("multibyte") { r = []; ["é", /é/].each { |q| "aébé".scan(q) { r << $~.begin(0) << $~.byteoffset(0) } }; r }
t("many") { n = 0; ["ab", /ab/].each { |q| ("ab" * 5000).scan(q) { n += $~.begin(0) } }; n }
t("gc") { r = 0; ["a", /a/].each { |q| ("a" * 300).scan(q) { |m| r += (m * 50).size + $~.pre_match.size } }; r }
t("lambda") { f = ->(q) { "hello".scan(q) { |m| return_it = $~; m << return_it[0] } }; [f.("l"), f.(/l/)] }
def held(x) = [x, 1][0]
t("pattern gone") { pat = +"a"; "xaby".scan(held(pat)) { pat.replace("q") }; $~ }
t("pattern moves") { pat = +"a"; r = []; "xabyb".scan(held(pat)) { |m| r << m; pat.replace("b") }; [r, $~[0], $~.pre_match] }
t("pattern same") { pat = +"a"; "xabya".scan(held(pat)) { pat.replace("a") }; [$~[0], $~.pre_match] }
