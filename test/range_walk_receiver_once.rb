# The receiver of a walk whose value is not used runs once.
$n = 0
def mk(e) = ($n += 1; e ? (1..e) : (1..))
def t(n)
  $n = 0
  yield
  puts "#{n}: #{$n}"
end
z = ARGV.empty? ? 5 : nil
t("slice") { mk(z).each_slice(2) { |a| break a } }
t("cons") { mk(z).each_cons(2) { |a| break a } }
t("inject") { mk(z).inject(1) { |a, i| a + i } }
t("inject0") { mk(z).inject { |a, i| a + i } }
t("sum") { mk(z).sum { |i| i } }
t("sum br") { mk(z).sum { |i| break i } }
t("find_index") { mk(z).find_index(3) }
t("sort_by") { mk(z).sort_by { |i| -i } }
t("slice v") { p mk(z).each_slice(2) { |a| a } }
