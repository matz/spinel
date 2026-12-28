# An undefined method's call as an operand: the NoMethodError comes when the
# call runs. The program did not compile, where the operator is one of these
# or where the result goes to a place that holds another kind of value.
def try(name)
  yield
  puts "#{name}: no error"
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end
try("/") { 2 / "a".nosuch }
try("%") { 2 % [1].nosuch }
try("div") { 2.div([1].nosuch) }
try("modulo") { 2.modulo([1].nosuch) }
try("-@") { -[1].nosuch }
try("+@") { +[1].nosuch }
try("1 + -@") { 1 + -[1].nosuch }
try("==") { 1 == [1].nosuch }
try("!=") { 1 != [1].nosuch }
try("Float ==") { 1.5 == [1].nosuch }
try("String ==") { "a" == [1].nosuch }
try("Symbol ==") { :a == [1].nosuch }
try("Array ==") { [1] == [1].nosuch }
try("true ==") { true == [1].nosuch }
try("== of a sum") { 1 == 1 + [1].nosuch }
try("condition") { 1 == [1].nosuch ? 1 : 2 }
try("order") { [puts("left")].size / [puts("right")].nosuch }

# the place holds another kind of value
try("Array variable") { a = [1]; a = 1 + [1].nosuch; a }
try("Array element") { a = ["x"]; a[0] = 1 + [1].nosuch }
try("<<") { a = ["x"]; a << 1 + [1].nosuch }
try("conditional") { x = [1].size == 1 ? 1 + [1].nosuch : "x"; x }
try("interpolation") { "a#{1 + [1].nosuch}" }

# a block's value, where another call's block answers another kind
class K; end
def string = yield.inspect
def array = yield.inspect
def hash_of = yield.inspect
def object = yield.inspect
def range = yield.inspect
puts string { "x" }, array { [1] }, hash_of { {a: 1} }, object { K.new }[0, 4], range { 1..2 }
try("String block") { string { 1 + [1].nosuch } }
try("Array block") { array { 1.5 * [1].nosuch } }
try("Hash block") { hash_of { 2 ** [1].nosuch } }
try("object block") { object { 1 + (2 * [1].nosuch) } }
try("Range block") { range { 1 - [1].nosuch } }
