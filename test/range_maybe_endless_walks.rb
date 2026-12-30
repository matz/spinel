# spinel: int64
# A Range known to be endless only as the program runs is walked until the block
# leaves: each_slice, each_cons, inject, sum, sort_by, and find_index up to its value.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue StandardError => e
  puts "#{n}: #{e.class}: #{e.message}"
end
def sl(r) = r.each_slice(2) { |a| break a if a[0] > 1 }
def co(r) = r.each_cons(2) { |a| break a if a[0] > 1 }
def fi(r) = r.find_index(3)
def ij(r) = r.inject(10) { |a, i| break a if i > 3; a + i }
def ew(r) = r.each_with_object([]) { |i, a| break a if i > 3; a << i }
def ma(r) = r.map { |i| break i if i > 3; i }
def cy(r) = r.cycle(2) { |i| break i if i > 3 }
def en(r) = r.each_slice(2).first(1)
def ec(r) = r.each_entry { |i| break i if i > 3 }
def fm(r) = r.flat_map { |i| break i if i > 3; [i] }
def pa(r) = r.partition { |i| break i if i > 3; i }
def su(r) = r.sum { |i| break i if i > 3; i }
def cw(r) = r.chunk_while { |a, b| b % 3 != 0 }.first(1)
def gb(r) = r.group_by { |i| break i if i > 3; i }
t("sl") { [sl(1..5), sl(1..)] }
t("co") { [co(1..5), co(1..)] }
t("fi") { [fi(1..5), fi(1..)] }
t("ij") { [ij(1..5), ij(1..)] }
t("ew") { [ew(1..5), ew(1..)] }
t("ma") { [ma(1..5), ma(1..)] }
t("cy") { [cy(1..5), cy(1..)] }
t("en") { [en(1..5), en(1..)] }
t("ec") { [ec(1..5), ec(1..)] }
t("fm") { [fm(1..5), fm(1..)] }
t("pa") { [pa(1..5), pa(1..)] }
t("su") { [su(1..5), su(1..)] }
t("cw") { [cw(1..5), cw(1..)] }
t("gb") { [gb(1..5), gb(1..)] }
$n = 0
def mk(e) = ($n += 1; e ? (1..e) : (1..))
def st(r, o)
  r.each_slice(3) { |a, b, c| o << [a, b, c]; break if o.size > 2 }
  r.each_cons(2) { |a, b| next if a == 1; o << a + b; break if a > 2 }
  o
end
def sb(r) = r.sort_by { |i| break i if i > 3; -i }
def rd(r) = r.reduce { |a, i| break a if i > 3; a * i }
def nx(r) = r.sum { |i| next 0 if i.odd?; break :big if i > 6; i }
def sf(r) = r.sum(0.0) { |i| break 1.5 if i > 6; i / 2.0 }
def fx(r, v) = r.find_index(v)
def ne(r) = r.each_slice(2) { |a| r.each_cons(2) { |b| break a + b if b[0] > 2 }; break a if a[0] > 2 }
t("st") { [st(1..7, []), st(1.., [])] }
t("sb") { [sb(1..3), sb(1..9), sb(1..)] }
t("rd") { [rd(1..3), rd(1..)] }
t("nx") { [nx(1..5), nx(1..)] }
t("sf") { [sf(1..5), sf(1..)] }
t("fx") { [fx(1..5, 9), fx(1..5, 2.0), fx(1.., 9), fx(4.., 4), fx(1..5, "a")] }
t("once") { mk(nil).each_slice(2) { |a| break a }; mk(5).inject(1) { |a, i| a + i }; mk(nil).sum { |i| break i }; mk(nil).find_index(3); $n }
t("ne") { [ne(1..6), ne(1..)] }
t("val") { r = mk(4); r.each_slice(3) { |a| a }.inspect }
t("size0") { r = mk(nil); r.each_slice(0) { |a| break a } }
t("neg") { r = mk(nil); r.each_cons(-1) { |a| break a } }
t("max") { r = (9223372036854775800..); r = (1..3) if $n < 0; n = 0; r.each_slice(2) { |a| n += 1; break a } }
t("empty") { r = (5..1); r = (1..) if $n < 0; [r.each_slice(2) { |a| 1 }, r.inject(3) { |a, i| i }, r.sum { |i| i }, r.inject { |a, i| i }] }
t("each.inject") { r = mk(nil); r.each.inject(10) { |a, i| break a if i > 4; a + i } }
t("big") { r = mk(100000); [r.sum { |i| i }, r.inject(0) { |a, i| a + i }, r.each_slice(7) { |a| a }.size] }
