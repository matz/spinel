# inject and reduce with a block handed on as &b, where the receiver may have a method of the name of its own:
# that method's block takes what it yields, not a fold's two values
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class} #{e.message}"
end
class Z
  def inject(*a) = block_given? ? yield(a) : [:none, a]
  def reduce(*a) = block_given? ? yield(1, 2, 3) : [:none, a]
end
class One
  def inject(*a) = yield(7)
  def reduce(*a) = yield
end
def send1(o, m, *a, &b) = o.__send__(m, *a, &b)
def inj(o, *a, &b) = o.inject(*a, &b)
def inj0(o, &b) = o.inject(&b)
def inj1(o, x, &b) = o.inject(x, &b)
def red0(o, &b) = o.reduce(&b)
def red1(o, x, &b) = o.reduce(x, &b)
L2 = lambda { |a, x| [a, x] }
L1 = lambda { |a| [a] }
[[6, 7], Z.new, One.new, { a: 1, b: 2 }, 1..3, [], [[1, 2], [3, 4]], ["a", "b"].each, nil].each_with_index do |e, i|
  t("#{i} send") { send1(e, :inject, []) { |x| x } }
  t("#{i} send2") { send1(e, :inject, 5) { |x, y| [x, y] } }
  t("#{i} splat") { inj(e, 5) { |*r| r } }
  t("#{i} inj0") { inj0(e) { |x, y| [x, y] } }
  t("#{i} inj1") { inj1(e, 0) { |x| x } }
  t("#{i} red0") { red0(e) { |*r| r } }
  t("#{i} red1") { red1(e, 9) { |x, y, z| [x, y, z] } }
  t("#{i} none") { inj1(e, 1) } unless e.nil?
  t("#{i} l2") { e.inject(&L2) }
  t("#{i} l1") { e.inject(&L1) }
  pr = proc { |x| x }
  t("#{i} pr") { e.inject(3, &pr) }
  t("#{i} brk") { inj1(e, 0) { |x| break x } }
end

# (a send by name alone, whose method is spliced per class)
class Only
  def inject(*a) = yield(a)
end
def by_name(o, m, *a, &b) = o.__send__(m, *a, &b)
[[6, 7], Only.new].each { |e| p by_name(e, :inject, []) { |x| x } }
[[6, 7], Only.new].each { |e| p by_name(e, :inject, 5) { |*r| r } }
[[6, 7], Only.new].each { |e| p by_name(e, :inject, 5) { |x| break [x, :left] } }
