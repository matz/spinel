# A call no method answers, as the operand of a number's operator: it raises
# NoMethodError wherever the operator's value goes, an Array's element or a
# line of puts among them.
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError, TypeError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
class Kept
  attr_reader :v
  def initialize = @v = 1
  def set(a) = @v = 1 + a.nosuch
end
$g = 1
t("array") { [0, 1 + [2].nosuch, 3] }
t("array last") { [0, 1 * "a".nosuch] }
t("array nested") { [[1, 1 - [2].nosuch], [3, 4]] }
t("array twice") { [7, 1 + 2 * [2].nosuch] }
t("array paren") { [1, 1 + ([2].nosuch), *[3]] }
t("array floats") { [1.5 + [2].nosuch, 2.5] }
t("array dot call") { [1.+([2].nosuch), 3] }
t("array nil") { [1 + nil.nosuch, 2] }
t("array nil floats") { [1.5 / nil.nosuch(3), 2] }
t("array order") { [puts("first") || 1, 1 + [2].nosuch, puts("never") || 2] }
t("push") { a = [1, 2]; a << 1 + [2].nosuch; a }
t("push two") { a = [1, 2]; a.push(3, 1 + [2].nosuch); a }
t("global") { $g = 1 + [2].nosuch; $g }
t("ivar") { Kept.new.set([2]) }
t("first") { [1, 1 + [2].nosuch].first }
t("puts") { puts(1 + [2].nosuch) }
t("puts float") { puts(1.0 * [2].nosuch) }
t("puts sign") { puts(-[2].nosuch) }
t("puts twice") { puts(1 + 2 * [2].nosuch) }
t("puts nil") { puts(nil.nosuch) }
t("puts nil operand") { puts 1, 1 + nil.nosuch }
t("print") { print(1 + [2].nosuch) }
t("print nil") { print(nil.nosuch(1)) }
t("safe") { puts(nil&.nosuch); [nil&.nosuch, 1] }
t("safe operand") { [1 + nil&.nosuch, 2] }
t("rescued") { [(1 + [2].nosuch rescue 7), 3] }
t("not run") { [1, true ? 2 : 1 + [2].nosuch] }
t("answered") { [1 + nil.to_i, 2.5 + nil.to_f, nil.to_a, nil & 1, nil.inspect] }
