# map, select and reject over a Range that only the run tells is endless walk it until the block leaves
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
def m(r) = r.map { |x| break x if x > 3; x * 2 }
t("map") { [m(1..), m(1..3), m(1...3), m(3..1), m(-2..2)] }
def s(r) = r.select { |x| break [x] if x > 3; x.odd? }
t("select") { [s(1..), s(1..3), s(1...1)] }
def j(r) = r.reject { |x| break [x] if x > 3; x.odd? }
t("reject") { [j(1..), j(1..3)] }
t("beginless") { m(..3) }
t("both open") { m(nil..nil) }
def str(r) = r.map { |x| break "end" if x > 3; "s#{x}" }
t("strings") { [str(1..), str(1..2)] }
def mix(r) = r.map { |x| break if x > 3; x.odd? ? x : nil }
t("nil values") { [mix(1..), mix(1..3)] }
def wr(r) = r.map { |x| x += 1; break x if x > 5; x }
t("param written") { [wr(1..), wr(1..3)] }
def np(r) = (n = 0; r.map { n += 1; break n if n > 4; n })
t("no param") { [np(1..), np(1..3)] }
def cl(r) = r.map { |x| break x if x > 4; -> { x } }
t("captured") { a = cl(1..3); [cl(1..), a.map(&:call)] }
def nx(r) = r.map { |x| break :e if x > 4; next 0 if x == 2; x }
t("next") { [nx(1..), nx(1..3)] }
def rs(r) = r.map { |*x| break x if x[0] > 2; x }
t("rest") { [rs(1..), rs(1..2)] }
def bx(r) = r.map { |x| break x if x.is_a?(Integer) && x > 3; x = "s" if x == 2; x }
t("boxed param") { [bx(1..), bx(1..3)] }
def th(r) = catch(:d) { r.select { |x| throw :d, x if x > 6; true } }
t("throw") { [th(1..), th(1..3)] }
t("raise") { r = (1..); r = (1..2) if ARGV.size > 5; r.map { |x| raise ArgumentError, "at #{x}" if x > 3 } }
t("float end") { (1..3.5).map { |x| x } }
t("step") { (1..9).step(3).map { |x| x } }
def lp(r) = (r.map { |x| break if x > 3; x }; 1)
t("statement") { [lp(1..), lp(1..2)] }
t("nil end") { n = nil; n = 5 if ARGV.size > 9; (1..n).map { |x| break x if x > 3 } }
t("nil end select") { n = nil; n = 5 if ARGV.size > 9; (1..n).select { |x| break x if x > 3; true } }
t("written range") { r = (1..4); r.map { |x| r = (7..9); x } }
t("symbol proc") { [m(1..2), (1..3).map(&:to_s)] }
def ns(r) = (n = 0; r.select { n += 1; break n if n > 4; n.odd? })
t("select no param") { [ns(1..), ns(1..3)] }
def nr(r) = (n = 0; r.reject { n += 1; break n if n > 4; n.odd? })
t("reject no param") { [nr(1..), nr(1..3)] }
t("empty blocks") { r = (1..3); r = (2..4) if ARGV.size > 5; [r.select {}, r.reject {}, r.map {}] }
def cs(r) = (a = []; b = r.select { |x| break a if x > 4; a << -> { x }; x > 1 }; [a.map(&:call), b.is_a?(Array)])
t("select captured") { [cs(1..3)] }
def bs(r) = r.select { |x| x = "s" if x == 2; break :e if x == 5; x }
t("select param written") { [bs(1..), bs(1..3)] }
def wn(r) = r.select { |x| break [x] if x > 4; x += 1; x > 2 }
t("select number written") { [wn(1..), wn(1..3)] }
def wj(r) = r.reject { |x| break [x] if x > 4; x += 1; x > 2 }
t("reject number written") { [wj(1..), wj(1..3)] }
