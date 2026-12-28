# A walk of a Hash's blockless Enumerator keeps the pairs it started with, whatever walks the same Enumerator in its block
h = {a: 1, b: 2, c: 3}
e = h.each
seen = []
e.each { |k, v| seen << k; if k == :a then h.delete(:a); e.to_a end }
p seen
h = {a: 1, b: 2, c: 3}
e = h.each
seen = []
e.each { |k, v| seen << k; if k == :a then h.delete(:a); e.next end }
p seen, e.next
h = {a: 1, b: 2, c: 3}
e = h.each_slice(1)
seen = []
e.each { |s| seen << s; if s == [[:a, 1]] then h.delete(:a); e.to_a end }
p seen
h = {a: 1, b: 2, c: 3}
e = h.map
r = e.with_index { |(k, v), i| if i == 0 then h.delete(:a); e.to_a end; [k, i] }
p r
h = {a: 1, b: 2, c: 3}
e = h.each_with_index
r = e.map { |(k, v), i| if i == 0 then h.delete(:a); e.to_a end; [k, i] }
p r
h = {a: 1, b: 2, c: 3}
e = h.reverse_each
seen = []
e.each { |k, v| seen << k; if k == :c then h.delete(:c); e.to_a end }
p seen
h = {a: 1, b: 2, c: 3}
e = [h.each, 1].first
seen = []
e.each { |k, v| seen << k; if k == :a then h.delete(:a); e.to_a end }
p seen
def t(n)
  h = {a: 1, b: 2, c: 3}
  once = true
  hit = -> { if once then once = false; h.delete(:a); $e.to_a; $e.size; end }
  puts "#{n}: #{yield(h, hit).inspect}"
rescue => x
  puts "#{n}: #{x.class}: #{x.message}"
end
t("lazy map") { |h, hit| $e = e = h.each; e.lazy.map { |k, v| hit.(); k }.to_a }
t("find") { |h, hit| $e = e = h.each; e.find { |k, v| hit.(); k == :b } }
t("take_while") { |h, hit| $e = e = h.each; e.take_while { |k, v| hit.(); k != :c } }
t("each_slice") { |h, hit| $e = e = h.each; r = []; e.each_slice(1) { |s| hit.(); r << s }; r }
t("each_slice enum") { |h, hit| $e = e = h.each; r = []; e.each_slice(1).each { |s| hit.(); r << s }; r }
t("with_object") { |h, hit| $e = e = h.each; e.with_object([]) { |(k, v), m| hit.(); m << k } }
t("each_entry") { |h, hit| $e = e = h.each; r = []; e.each_entry { |x| hit.(); r << x }; r }
t("inject") { |h, hit| $e = e = h.each; e.inject([]) { |m, x| hit.(); m + [x] } }
t("zip") { |h, hit| $e = e = h.each; r = []; [1, 2, 3].zip(e) { |x| hit.(); r << x }; r }
t("group_by") { |h, hit| $e = e = h.each; e.group_by { |k, v| hit.(); k } }
t("reverse_each") { |h, hit| $e = e = h.each; r = []; e.reverse_each { |x| hit.(); r << x }; r }
t("each_with_index") { |h, hit| $e = e = h.each; r = []; e.each_with_index { |x, i| hit.(); r << [x, i] }; r }
t("cycle") { |h, hit| $e = e = h.each; r = []; e.cycle(1) { |x| hit.(); r << x }; r }
t("select") { |h, hit| $e = e = h.select; e.each { |k, v| hit.(); true } }
t("boxed find") { |h, hit| $e = e = [h.each, 1].first; e.find { |k, v| hit.(); k == :b } }
t("boxed map") { |h, hit| $e = e = [h.each, 1].first; e.map { |k, v| hit.(); k } }
def y(e) = e.each { |x| yield x }
t("yield") { |h, hit| $e = e = h.each; r = []; y(e) { |x| hit.(); r << x }; r }
t("proc") { |h, hit| $e = e = h.each; r = []; pr = proc { |k, v| hit.(); r << k }; e.each(&pr); r }
