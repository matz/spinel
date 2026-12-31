# `f = opts[:key]; f.to_proc` where the program's Symbols reach other keys:
# a Symbol under the key itself, by whatever way it came, makes its proc.
class T
  def m(*a) = "m#{a.size}"
end

def none(o) = (f = o[:none]) ? f.to_proc.call("ab") : nil
p none({ other: :size })
p none({ none: ->(s) { s * 2 } })
p none({ none: nil, other: :size })

def lit(o) = (f = o[:lit]) ? f.to_proc.call("ab") : nil
p lit({ other: :size }), lit({ lit: :upcase })

def put(o) = (f = o[:put]) ? f.to_proc.call("ab") : nil
h = { other: :size }
h[:put] = :reverse
p put(h)

def helper(o) = (f = o[:helper]) ? f.to_proc.call("ab") : nil
def install(h, k) = h[k] = :reverse
h = { other: :size }
install(h, :helper)
p helper(h)

def keys(o) = (f = o[:keys]) ? f.to_proc.call("ab") : nil
p keys({ other: :size }.merge({ "keys" => :upcase }.transform_keys(&:to_sym)))

def zipped(o) = (f = o[:zipped]) ? f.to_proc.call("ab") : nil
p zipped({ other: :size }.merge([:zipped].zip([:upcase]).to_h))

def inv(o) = (f = o[:inv]) ? f.to_proc.call("ab") : nil
p inv({ other: :size }.merge({ upcase: :inv }.invert))

def mem(o) = (f = o[:mem]) ? f.to_proc.call("ab") : nil
S = Struct.new(:other, :mem)
p mem(S.new(:size, :reverse).to_h)

class St
  attr_accessor :attr, :sent, :other
  def initialize = (@other = :size; @attr = @sent = nil)
  def attr_h = { other: @other, attr: @attr || false }
  def sent_h = { other: @other, sent: @sent || false }
end
def attr(o) = (f = o[:attr]) ? f.to_proc.call("ab") : nil
st = St.new
p attr(st.attr_h)
st.attr = :reverse
p attr(st.attr_h)

def sent(o) = (f = o[:sent]) ? f.to_proc.call("ab") : nil
p sent(st.sent_h)
st.send(:sent=, :upcase)
p sent(st.sent_h)

def kwd(o) = (f = o[:kwd]) ? f.to_proc.call("ab") : nil
def wrap(kwd: :reverse) = kwd({ other: :size, kwd: })
p wrap

def cst(o) = (f = o[:cst]) ? f.to_proc.call("ab") : nil
module Cf
  PICK = :reverse
end
p cst({ other: :size, cst: Cf::PICK })

def dflt(o) = (f = o[:dflt]) ? f.to_proc.call(T.new) : nil
p dflt({ other: :size })
