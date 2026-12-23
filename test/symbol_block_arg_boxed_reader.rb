# `&recv.reader` where the receiver is boxed and one of its classes also has a method of the name: the Symbol in
# another class's instance variable becomes a proc
class Col
  attr_reader :key
  def initialize = @key = { a: :upcase }[:a]
end
class Named
  def key = :swapcase
end
[Col.new, Named.new].each { |k| p %w[ab].map(&k.key) }
def m(k) = %w[aB].map(&k.key)
p m(Col.new), m(Named.new)
h = { a: Col.new, b: Named.new }
h.each_value { |k| p %w[Ab].map(&k.key) }

# a `&.` reader is left alone: the method's Symbol beside an instance variable no reader reads
class Unread; def initialize = @tag = :swapcase; end
class Meth; def tag = :upcase; end
def yd(s) = yield(s)
[Unread.new, Meth.new].each { |k| p((yd("xY", &(k&.tag)) rescue $!.class)) }

# a `&.` site does not change a plain one of the same reader
class Memo
  attr_writer :op
  def initialize = @op = :swapcase
  def op; @op ||= :to_s; end
end
class Wrap
  def initialize(o) = @o = o
  def go = ap_to("ab", &(@o&.op))
end
def ap_to(s, &f) = f.call(s)
begin
  Wrap.new(Memo.new).go
rescue TypeError
end
m1 = ARGV.empty? ? Memo.new : Memo.new
p ap_to("ab", &m1.op)

# a site that joins a boxed reader with a literal does not change one whose receiver's class is known
class Acc
  attr_accessor :pk
  def initialize(k = :upcase) = @pk = k
end
a = Acc.new
a.pk = :reverse
p yd("ab", &a.pk)
[Acc.new, Acc.new].each { |k| p yd("ab", &(k.pk || :to_s)) if ARGV.size > 3 }
