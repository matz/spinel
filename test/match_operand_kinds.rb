# String#=~ and Symbol#=~ with an operand that is no Regexp hand it the call: nil answers nil, a value without =~ raises
class Mt; def =~(o) = [:mt, o]; end
class No; def =~(o) = nil; end
class Plain; end
class Sub < String; end
class ToS; def to_str = "b"; end
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError, TypeError, ArgumentError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
t("int") { "ab" =~ 3 }
t("float") { "ab" =~ 1.5 }
t("symbol") { "ab" =~ :b }
t("string") { "ab" =~ "b" }
t("nil") { "ab" =~ nil }
t("true") { "ab" =~ true }
t("array") { "ab" =~ [1] }
t("hash") { "ab" =~ { a: 1 } }
t("own") { "ab" =~ Mt.new }
t("plain") { "ab" =~ Plain.new }
t("sub") { "ab" =~ Sub.new("b") }
t("to_str") { "ab" =~ ToS.new }
t("var int") { x = 3; "ab" =~ x }
t("var own") { x = Mt.new; "ab" =~ x }
t("boxed all") { [3, nil, /b/, Mt.new].map { |x| "ab" =~ x } }
t("boxed own") { [Mt.new, /b/].map { |x| "ab" =~ x } }
t("boxed int") { [3, /b/].map { |x| "ab" =~ x } }
t("boxed str") { ["b", /b/].map { |x| "ab" =~ x } }
t("boxed nil") { [nil, /b/].map { |x| "ab" =~ x } }
t("sym recv int") { :ab =~ 3 }
t("sym recv str") { :ab =~ "b" }
t("sym recv own") { :ab =~ Mt.new }
t("sym recv nil") { :ab =~ nil }
t("re int") { /b/ =~ 3 }
t("re sym") { /b/ =~ :ab }
t("re own") { /b/ =~ Mt.new }
t("re to_str") { /b/ =~ ToS.new }
t("nomatch int") { "ab" !~ 3 }
t("nomatch str") { "ab" !~ "b" }
t("nomatch own") { "ab" !~ Mt.new }
t("nomatch nil") { "ab" !~ nil }
t("cond") { ("ab" =~ Mt.new) ? 1 : 2 }
t("nil recv") { nil =~ /b/ }
t("int recv") { 3 =~ /b/ }
t("int recv no") { 3 !~ /b/ }
t("sym nomatch own") { :ab !~ Mt.new }
t("own nil answer") { "ab" !~ No.new }
t("own nil cond") { ("ab" =~ No.new) ? 1 : 2 }
t("order") { l = []; ["ab"][(l << :r; 0)] =~ (l << :a; nil); l }
t("order lit") { l = []; begin; "ab" =~ (l << :a; 3); rescue NoMethodError; l << :e; end; l }
t("clears") { "ab" =~ /b/; "ab" =~ nil; $~ }
t("clears raise") { "ab" =~ /b/; begin; "ab" =~ 3; rescue NoMethodError; end; $~[0] }
t("var recv own") { s = "ab"; s =~ Mt.new }
t("var sym own") { s = :ab; m = Mt.new; s =~ m }
t("method arg") { s = "ab"; s =~ 3.succ }
t("stmt") { "ab" =~ 3; 1 }
t("stmt nil") { "ab" =~ nil; 1 }
t("if nil") { if "ab" =~ nil then 1 else 2 end }
t("and") { x = "ab" =~ nil; x.nil? && !x }
t("range") { "ab" =~ (1..2) }
t("proc") { "ab" =~ proc { 1 } }
t("class") { "ab" =~ Plain }
t("rat") { "ab" =~ 1r }
t("big") { "ab" =~ 10**30 }
t("ensure nil recv") { nil =~ 3 }
def par(given) = given =~ Mt.new
t("param") { par("ab") }
t("changed before") { u = "ab"; u = u + "c"; u =~ Mt.new }
t("in a loop") { %w[a b].map { |v| v =~ Mt.new } }
t("from outside") { w = "x"; [1].map { w =~ Mt.new } }
def unrelated = (x9 = "noise"; proc { x9 = "changed" })
t("same name elsewhere") { unrelated.call; x9 = "ab"; x9 =~ Mt.new }
