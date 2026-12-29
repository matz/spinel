# map, select and reject over an endless Range read out of an Array or an attribute walk it until the block leaves
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
def hold(x) = [x, "a", nil][0]
t("map") { hold(1..).map { |x| break x if x > 3; x } }
t("flat_map") { a = []; hold(1..).flat_map { |x| a << x; break a if x > 3; [x] } }
t("filter_map") { hold(1..).filter_map { |x| break x if x > 3; x } }
t("select") { hold(1..).select { |x| break [x] if x > 3; true } }
t("reject") { hold(1..).reject { |x| break [x] if x > 3; true } }
t("closed") { hold(1..3).map { |x| x * 2 } }
t("closed select") { hold(1..3).select { |x| x.odd? } }
t("beginless") { hold(..3).map { |x| x * 2 } }
t("beginless select") { hold(..3).select { |x| x } }
t("infinite") { hold(1..Float::INFINITY).map { |x| break x if x > 3; x } }
t("infinite select") { hold(1..Float::INFINITY).select { |x| break x if x > 3; x } }
t("captured") { a = hold(1..3).map { |x| -> { x } }; a.map(&:call) }
t("nested") { [1, 2].map { |k| hold(k..).map { |x| break x if x > 5; x } } }
class Hold
  attr_accessor :r
end
t("attribute") { h = Hold.new; h.r = (1..3); a = h.r.map { |x| x }; h.r = (5..); [a, h.r.map { |x| break x if x > 7 }] }
t("attribute select") { h = Hold.new; h.r = (5..); h.r.select { |x| break x if x > 7; true } }
t("find_all") { hold(1..).find_all { |x| break x if x > 3; true } }
t("no param") { n = 0; hold(1..).select { n += 1; break n if n > 4; true } }
t("rest") { hold(1..).map { |*x| break x if x[0] > 2; x } }
t("throw") { catch(:d) { hold(1..).map { |x| throw :d, x if x > 6; x } } }
t("raise") { hold(1..).select { |x| raise ArgumentError, "at #{x}" if x > 3; true } }
t("twice") { r = hold(1..); [r.map { |x| break x if x > 3 }, r.map { |x| break x if x > 1 }, r] }
t("long") { hold(1..).map { |x| break x if x > 50_000; x } }
