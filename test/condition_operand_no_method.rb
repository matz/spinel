# A condition whose operand or receiver calls a method that does not exist raises where it runs
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue NameError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
$n = 0
def hit(v) = ($n += 1; v)
t("ternary") { (1 + [1].nosuch) ? 1 : 2 }
t("if") { if 1 + [1].nosuch then 1 else 2 end }
t("unless") { unless [1].nosuch * 2 then 1 end }
t("while") { while 1 - [1].nosuch; end }
t("until") { until 1 < [1].nosuch; end }
t("and") { (1 + [1].nosuch) && 3 ? 1 : 2 }
t("or") { nil || (1 + [1].nosuch) ? 1 : 2 }
t("not") { !(1 + [1].nosuch) ? 1 : 2 }
t("string") { ("a" + [1].nosuch) ? 1 : 2 }
t("array") { ([1] + [1].nosuch) ? 1 : 2 }
t("compare") { 1 == [1].nosuch ? 1 : 2 }
t("index") { [1, 2][[1].nosuch] ? 1 : 2 }
t("float") { (1.5 / [1].nosuch) ? 1 : 2 }
t("modifier") { x = 1; x = 2 if 1 + [1].nosuch; x }
t("chain") { ([1].nosuch + 1).foo ? 1 : 2 }
t("deep") { (1 + (2 + [1].nosuch)) ? 1 : 2 }
t("fine") { (1 + [1].size) ? 1 : 2 }
t("receiver args") { $n = 0; begin; [1].nosuch.foo(hit(1)) ? 1 : 2; rescue NoMethodError; end; $n }
t("receiver safe nav") { [1].nosuch&.foo ? 1 : 2 }
t("and receiver") { [1].nosuch.foo && 3 ? 1 : 2 }
t("and value") { x = (1 + [1].nosuch) && "s"; x }
t("or value") { x = (1 + [1].nosuch) || "s"; x }
t("and int") { x = (1 + [1].nosuch) && 3; x }
t("and right") { x = 3 && (1 + [1].nosuch); x }
t("and statement") { (1 + [1].nosuch) && hit(1) }
t("not reached") { $n = 0; begin; (1 + [1].nosuch) && hit(1); rescue NoMethodError; end; $n }
t("receiver paren") { ([1].nosuch).foo ? 1 : 2 }
def pick(i) = i == 0 ? nil : i
t("cond nil") { n = pick(0); n&.+([1].nosuch) ? 1 : 2 }
t("cond int") { n = pick(1); n&.+([1].nosuch) ? 1 : 2 }
t("if nil") { n = pick(0); if n&.*([1].nosuch) then 1 else 2 end }
t("literal") { 1&.+([1].nosuch) ? 1 : 2 }
