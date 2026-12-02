# respond_to? on a receiver that may be nil answers as nil does when it is nil: a class's respond_to_missing? is not
# asked of nil (nil's is Object's, false), and with a true include_all nil answers its private methods too.
def t(l)
  v = yield
  $stdout.puts("#{l} #{v.inspect}")
rescue StandardError => e
  $stdout.puts("#{l} #{e.class} #{e.message}")
end
class Q
  def respond_to_missing?(n, priv = false) = n == :zz || super
end
class W
  def respond_to_missing?(n, priv = false) = n == :ww ? :yes : nil
end
class P; end
class H
  def initialize(o) = @o = o
  def ask(n) = @o.respond_to?(n)
end
def q_or_nil(i) = i.odd? ? Q.new : nil
def w_or_nil(i) = i.odd? ? W.new : nil
def p_or_nil(i) = i.odd? ? P.new : nil
def pm(o) = o.respond_to?(:zz)
[1, 2].each do |i|
  n = q_or_nil(i)
  w = w_or_nil(i)
  pp = p_or_nil(i)
  s = i.odd? ? :zz : :yy
  t("#{i} lit") { n.respond_to?(:zz) }
  t("#{i} miss") { n.respond_to?(:qq) }
  t("#{i} rand") { n.respond_to?(:rand) }
  t("#{i} rand all") { n.respond_to?(:rand, true) }
  t("#{i} zz all") { n.respond_to?(:zz, true) }
  t("#{i} to_a") { n.respond_to?(:to_a) }
  t("#{i} str") { n.respond_to?("zz") }
  t("#{i} computed") { n.respond_to?(s) }
  t("#{i} flag") { f = i.odd?; n.respond_to?(:zz, f) }
  t("#{i} cond") { n.respond_to?(:zz) ? 1 : 2 }
  t("#{i} two") { [n.respond_to?(:zz), w.respond_to?(:ww)] }
  t("#{i} stmt") { n.respond_to?(:zz); 3 }
  t("#{i} w") { w.respond_to?(:ww) }
  t("#{i} w miss") { w.respond_to?(:qq) }
  t("#{i} ivar") { H.new(n).ask(:zz) }
  t("#{i} param") { pm(n) }
  t("#{i} if") { if n.respond_to?(:zz) then :y else :n end }
  t("#{i} plain rand all") { pp.respond_to?(:rand, true) }
  t("#{i} plain puts all") { pp.respond_to?(:puts, true) }
  t("#{i} plain init all") { pp.respond_to?(:initialize, true) }
  t("#{i} plain rand") { pp.respond_to?(:rand) }
end
