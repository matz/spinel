# A number's operator over an operand that calls a method that does not exist: the number is evaluated first
$l = []
def hit(v) = ($l << v; v)
def fl(v) = ($l << v; v.to_f)
def st(v) = ($l << v; v.to_s)
def ar(v) = ($l << v; [v])
def t(name)
  $l = []
  raised = begin
    yield
    "no raise"
  rescue NameError => e
    e.message
  end
  puts "#{name}: #{$l.inspect} #{raised}"
end
t("add") { hit(1) + [hit(2)].nosuch }
t("sub") { hit(1) - [hit(2)].nosuch }
t("mul") { x = hit(1) * [hit(2)].nosuch; x }
t("div") { hit(1) / [hit(2)].nosuch }
t("mod") { hit(1) % [hit(2)].nosuch }
t("lt") { hit(1) < [hit(2)].nosuch }
t("eq") { hit(1) == [hit(2)].nosuch }
t("float") { fl(1) + [hit(2)].nosuch }
t("float mul") { fl(1) * [hit(2)].nosuch }
t("shift") { hit(1) << [hit(2)].nosuch }
t("and bits") { hit(1) & [hit(2)].nosuch }
t("pow") { hit(1) ** [hit(2)].nosuch }
t("nested") { hit(1) + (hit(2) + [hit(3)].nosuch) }
t("arg") { [hit(1), [hit(2)].nosuch] }
t("call arg") { hit(hit(1) + [hit(2)].nosuch) }
t("no effect right") { hit(1) + [1].nosuch }
t("good") { hit(1) + [hit(2)].size }
t("local kept") { a = hit(1); b = a + [hit(2)].nosuch; hit(b) }
t("arg raise deep") { hit(1) + (2 * (3 - [hit(2)].nosuch)) }
t("ivar") { @a = hit(1) + [hit(2)].nosuch; hit(3) }
t("interp") { "#{hit(1) + [hit(2)].nosuch}" }
t("chain") { (hit(1) + [hit(2)].nosuch).to_s }
t("condition") { hit(1) < [hit(2)].nosuch ? hit(3) : hit(4) }
