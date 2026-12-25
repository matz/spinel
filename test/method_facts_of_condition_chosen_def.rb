# A Method of a def that a run-time condition chooses tells the arity,
# parameters, place, text and original name of the definition that ran, in
# every way a Method is taken; its Proc and its curry count the same.
C = ARGV.empty?
def facts(m) = p([m.arity, m.parameters, m.source_location.last, m.original_name, m.inspect.sub(/ \S+:(\d+)>/, ' F:\1>')])
class Base
  def plain(a, b, c) = a
  def self.cp(a) = a
end
class Kid < Base
  if C
    def plain(x) = x
  else
    def plain(a, b, c) = a
  end
  if C
    def self.cp(x, y = 1) = x
  else
    def self.cp(a) = a
  end
  if C
    def kw(a:, b: 2) = a
  else
    def kw(q) = q
  end
  alias kw2 kw
  if C then def pub(z, *r) = z else def pub(z) = z end
end
class Low < Kid; end
module M
  if C
    def mix(u, v) = u
  else
    def mix = 0
  end
  if C
    def self.fn(u, v, w) = u
  else
    def self.fn = 0
  end
end
class Inc; include M; end
class Re
  def one(a) = a
  if C
    def one(a, b) = a
  end
end
m = Kid.new.method(:plain)
p m.arity, m.parameters, m.source_location.last
p Kid.method(:cp).arity, Kid.method(:cp).parameters, Kid.method(:cp).source_location.last
p Kid.new.method(:kw).arity, Kid.new.method(:kw).parameters
p Kid.new.method(:kw2).arity, Kid.new.method(:kw2).parameters, Kid.new.method(:kw2).original_name
p Kid.new.method(:pub).arity, Low.new.method(:pub).parameters if C
p Low.method(:cp).arity, Low.instance_method(:kw).parameters
p Inc.new.method(:mix).arity, Inc.new.method(:mix).parameters, Inc.instance_method(:mix).arity
p M.method(:fn).arity, M.method(:fn).parameters, M.instance_method(:mix).arity
p Re.new.method(:one).arity, Re.new.method(:one).parameters
um = Kid.instance_method(:kw)
b = um.bind(Kid.new)
p b.arity, b.parameters, b.unbind.arity, b.owner, b.name
[Kid.new.method(:plain), Kid.method(:cp), Kid.new.method(:kw), Inc.new.method(:mix), M.method(:fn), Re.new.method(:one)].each { |x| facts(x) }
class Two
  if C
    def kw(q, r, s) = q
  else
    def kw(*t) = t
  end
end
[Kid.new, Two.new].each { |o| x = o.method(:kw); p x.arity, x.parameters, x.source_location.last; p o.method(:kw).arity, o.method(:kw).to_proc.arity }
class Mo
  if C
    def self.fn(z) = z
  else
    def self.fn(*z) = z
  end
end
[Mo, M].each { |k| x = k.method(:fn); p x.arity, x.parameters }
p Kid.new.method(:plain).to_proc.arity, Inc.new.method(:mix).to_proc.parameters
if C
  def top(a, b = 2) = a
else
  def top = 0
end
p method(:top).arity, method(:top).parameters
p Re.new.method(:one).curry[1][2] if C
p Re.new.method(:one).call(3, 4), M.method(:fn).call(5, 6, 7) if C
# the else branch's def, where the condition does not hold
class Other
  if !C
    def self.read(a, b) = a
    def inst(a, k: 1, &b) = a
  else
    def self.read(a) = [a]
    def inst(*r) = r
  end
  alias also inst
end
m = Other.method(:read)
p m.arity, m.parameters, m.unbind.parameters, m.to_proc.arity, m.curry[5]
p Other.instance_method(:inst).arity, Other.new.method(:inst).parameters
p Other.new.method(:also).original_name, Other.new.method(:also).arity
