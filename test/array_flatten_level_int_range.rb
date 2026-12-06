# spinel: int64
# Array#flatten's level is a C int, as CRuby's NUM2INT takes it: a level
# past it raises RangeError, typed and boxed receiver alike, where it read
# as a deep flatten (or none).
def ary(x) = x
def lvl(x) = x
def t(label)
  print label, ": "
  p yield
rescue RangeError => e
  puts "RangeError #{e.message}"
end
nested = ary([[1, [2]], 3])
boxed = [nested, "s"][0]
t("big") { nested.flatten(lvl(2147483648)) }
t("small") { nested.flatten(lvl(-2147483649)) }
t("word") { nested.flatten(lvl(9223372036854775807)) }
t("one") { nested.flatten(lvl(1)) }
t("all") { nested.flatten(lvl(-1)) }
t("int max") { nested.flatten(lvl(2147483647)) }
t("boxed big") { boxed.flatten(lvl(2147483648)) }
t("boxed one") { boxed.flatten(lvl(1)) }
t("typed") { [1, 2].flatten(lvl(2147483648)) }
t("typed ok") { [1, 2].flatten(lvl(3)) }
t("bang") { [[1], 2].flatten!(lvl(2147483648)) }
t("typed bang") { [1, 2].flatten!(lvl(-2147483649)) }
t("bang ok") { [[1], 2].flatten!(lvl(1)) }
