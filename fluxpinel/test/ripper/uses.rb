# The sources that Ripper takes, and what its methods answer
require "stringio"
require "ripper"
def t(l) = puts("#{l}: #{(begin; yield; rescue StandardError, ScriptError => e; "#{e.class} #{e.message[0, 40]}"; end).inspect}")
class Str; def to_str = "a = 1\n"; end
SRC = "def m(a, b = 2)\n  # c\n  \"x\#{a}y\" + 'z'\nend\n"
t("sexp") { Ripper.sexp(SRC) }
t("raw") { Ripper.sexp_raw("a.b(1) { |x| x }") }
t("lex") { Ripper.lex(SRC).map { |x| x[0, 3] } }
t("lex class") { Ripper.lex("a")[0].class }
t("tokenize") { Ripper.tokenize(SRC) }
t("parse") { Ripper.parse("1 + 1") }
t("io sexp") { Ripper.sexp(StringIO.new("a = 1\n")) }
t("io lex") { Ripper.lex(StringIO.new("a = 1\n")).map { |x| x[0, 3] } }
t("io tokenize") { Ripper.tokenize(StringIO.new("a = 1\n")) }
t("file") { File.open(__FILE__) { |f| Ripper.sexp(f)[0] } }
t("to_str") { Ripper.sexp(Str.new) }
t("to_str tok") { Ripper.tokenize(Str.new) }
t("nil") { Ripper.sexp(nil) }
t("int") { Ripper.sexp(5) }
t("bad") { Ripper.sexp("def x") }
t("bad lex") { Ripper.lex("def x (").map { |x| x[0, 3] } }
t("lex lineno") { Ripper.lex("a", "f.rb", 10).map { |x| x[0, 3] } }
t("new") { Ripper.new("a = 1").parse }
t("new io") { Ripper.new(StringIO.new("a = 1")).parse }
t("error?") { r = Ripper.new("def"); r.parse; r.error? }
class Sx < Ripper::SexpBuilder; def on_int(t) = [:myint, t]; end
t("SexpBuilder") { Sx.new("a = 1").parse }
t("PP") { Ripper::SexpBuilderPP.new("a(1, 2)").parse }
t("PARSER_EVENTS") { [Ripper::PARSER_EVENTS.size, Ripper::PARSER_EVENTS.include?(:command)] }
t("SCANNER_EVENTS") { Ripper::SCANNER_EVENTS.sort.first(3) }
t("EVENTS") { Ripper::EVENTS.size }
t("Lexer") { Ripper::Lexer.new("a").lex.map { |x| x[0, 3] } }
t("EXPR") { Ripper::EXPR_BEG }
t("warn") { require "ripper" }
t("lex block") { Ripper.lex("a = 1").map { |_, ev, tok| [ev, tok] } }
t("lex pos") { Ripper.lex("a\nb").map { |(line, col), ev, tok, st| [line, col, ev, tok, st.nil?] } }
t("lex elem") { e = Ripper.lex("a = 1")[0]; [e.class, e == e, e[0, 3], e[1], e.size, e[3].class.name[/\w+\z/], e[3].to_i.class] }
t("lex to_str") { Ripper.lex(Str.new).each_with_object([]) { |(_, ev), a| a << ev } }
t("lex group") { Ripper.lex("a b c").group_by { |_, ev,| ev }.transform_values(&:size) }
t("Lexer block") { Ripper::Lexer.new("a = 1").lex.map { |_, ev, tok| [ev, tok] } }
t("Lexer parse") { Ripper::Lexer.new("a = 1").parse.map { |e| [e.event, e.tok] } }
