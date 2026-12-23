# A private or protected method called with an explicit receiver is refused as
# private or protected, not as undefined: on a variable that is nil, where
# NilClass is reopened, and by a public_send whose name the run gives and whose
# count the method does not take.
class NilClass
  private def np(*a) = a
  private def np0 = 1
  protected def nq = 2
  def pub(a = 0) = [:nil, a]
end

def t(label)
  puts "#{label}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{label}: #{e.message}"
rescue ArgumentError => e
  puts "#{label}: ArgumentError #{e.message}"
end

def str(i) = i > 0 ? "s" : nil
def int(i) = i > 0 ? 5 : nil
def flo(i) = i > 0 ? 1.5 : nil

s = str(0)
i = int(0)
f = flo(0)
t("str np") { s.np(1) }
t("str np0") { s.np0 }
t("str nq") { s.nq }
t("str none") { s.none }
t("str public_send") { s.public_send(:np, 2) }
t("int np") { i.np("a") }
t("int nq") { i.nq }
t("flo np0") { f.np0 }
t("str pub") { s.pub(3) }
t("not nil str") { str(1).np(1) }
t("not nil int") { int(1).nq }

class P
  def initialize(tag = :p) = @tag = tag
  def open(a) = a
  def inside(name) = public_send(name, 1, 2)
  private def s0 = 1
  private def s1(a) = a
  private def sk(k:) = k
  private attr_accessor :w
  protected def pr(a) = a
  def self.cm(a) = a
  private_class_method :cm
end
class Q < P
  public :s1
end
class R < P
  private def open(a) = a
end
class M
  private def s1(a) = a
  def method_missing(name, *a) = [:missing, name, a]
  def respond_to_missing?(*) = true
end

def note(v) = (print "<", v, ">"; v)

names = %w[s0 s1 sk w w= pr open none]
q = P.new
names.each do |n|
  t("P #{n} 0") { q.public_send(n) }
  t("P #{n} 2") { q.public_send(n, note("a"), note(2)) }
  t("P #{n} k") { q.public_send(n, [1], k: note(3), z: 4) }
  t("inside #{n}") { q.inside(n) }
end
sub = Q.new
%w[s0 s1 pr].each { |n| t("Q #{n}") { sub.public_send(n, 1, 2) } }
low = R.new
%w[open s1].each { |n| t("R #{n}") { low.public_send(n, 1, 2) } }
mm = M.new
%w[s1 none].each { |n| t("M #{n}") { mm.public_send(n, 1, 2) } }
%w[cm none].each { |n| t("class #{n}") { P.public_send(n, 1, 2) } }

# the exception holds the receiver, the name and the arguments
%w[s1 w pr].each do |n|
  q.public_send(n, note("x" * 3), [2])
rescue NoMethodError => e
  p e.receiver.equal?(q), e.name, e.args
end

# send reaches the method, and the count is its own error
%w[s0 s1].each { |n| t("send #{n}") { q.send(n, 1, 2) } }

# a method closed after the first call
class Late
  def z(a) = a
end
late = Late.new
%w[z].each { |n| t("before") { late.public_send(n) } }
class Late
  private :z
end
%w[z].each { |n| t("after") { late.public_send(n) } }
