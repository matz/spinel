# scan with a String pattern checks the pattern, the String and their encodings, and $~ follows a force_encoding in the block
def held(x) = [x, 1][0]
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue ArgumentError, RegexpError, EncodingError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
U = "aé"; B = "a\xC3".b; A = "aba"; AB = "aba".b; BR = "a\xC3"
t("u/b") { U.scan("\xC3".b) }
t("u/b none") { U.scan("\xFF".b) }
t("u/u") { U.scan("é") }
t("u/ab") { U.scan("a".b) }
t("u/broken") { U.scan("\xC3") }
t("b/u") { B.scan("é") }
t("b/b") { B.scan("\xC3".b) }
t("b/a") { B.scan("a") }
t("b/broken") { B.scan("\xC3") }
t("a/b") { A.scan("\xC3".b) }
t("a/u") { A.scan("é") }
t("a/broken") { A.scan("\xC3") }
t("ab/u") { AB.scan("é") }
t("broken/a") { BR.scan("a") }
t("broken/u") { BR.scan("é") }
t("broken/broken") { BR.scan("\xC3") }
t("broken/b") { BR.scan("\xC3".b) }
t("empty/b") { "".scan("\xC3".b) }
t("empty/broken") { "".scan("\xC3") }
t("u/empty") { U.scan("") }
t("u/empty b") { U.scan("".b) }
t("broken/empty") { BR.scan("") }
t("block") { r = []; U.scan("\xC3".b) { |m| r << m }; r }
t("block ok") { r = []; U.scan("a".b) { |m| r << m }; r }
t("block match") { r = []; U.scan("\xC3".b) { r << $~[0] }; r }
t("block value") { x = B.scan("é") { 1 }; x }
t("boxed") { U.scan(held("\xC3".b)) }
t("boxed block") { r = []; U.scan(held("\xC3".b)) { |m| r << m }; r }
t("boxed broken block") { r = []; U.scan(held("\xC3")) { |m| r << m }; r }
t("boxed subject") { held(U).scan("\xC3".b) }
t("force literal") { s = +"éa"; s.scan(/a/) { s.force_encoding("BINARY") }; [$~.begin(0), $~[0].encoding] }
t("force read") { s = +"éa"; s.scan(/a/) { $~.begin(0); s.force_encoding("BINARY") }; $~.begin(0) }
t("force runtime re") { s = +"éa"; s.scan(held(/a/)) { s.force_encoding("BINARY") }; $~.begin(0) }
t("force boxed str") { s = +"éa"; s.scan(held("a")) { s.force_encoding("BINARY") }; $~.begin(0) }
t("force back") { s = +"éa"; s.scan(/a/) { s.force_encoding("BINARY"); $~.begin(0); s.force_encoding("UTF-8") }; $~.begin(0) }
t("force rows") { s = +"éa"; s.scan(/(a)/) { s.force_encoding("BINARY") }; $~.begin(1) }
t("force same") { s = +"éa"; s.scan(/a/) { s.force_encoding("UTF-8") }; $~.begin(0) }
t("text") { "ab".scan("a\"/\n\t\xC3é") }
t("text kinds") { "ab".scan("\x01\e\xFF#\\d\xE3\x81\x82") }
t("text astral") { "ab".scan("\xF0\x9F\x98\x80\xC3") }
t("text overlong") { "ab".scan("\xC0\xAF") }
t("text surrogate") { "ab".scan("\xED\xA0\x80") }
t("text past the last") { "ab".scan("\xF4\x90\x80\x80") }
t("text cut") { "ab".scan("\xE3\x81a") }
t("text after backslash") { "ab".scan("\\\xE3\x81\x82\xFF\\\\\xFF\\") }
begin
  "ab".scan("a\\\xFFb\\\xE3\x81")
rescue RegexpError => e
  puts e.message.b.inspect
end
