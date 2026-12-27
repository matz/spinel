# A yield's value that leaves through a block's or a loop's own slot, where
# the call sites' blocks answer different types.
def thn = 1.then { yield }
p thn { 3 }, thn { "s" }, thn { 2.5 }, thn { nil }

def nested = 1.then { |x| x.then { |y| yield(x + y) } }
p nested { |z| z }, nested { |z| "s#{z}" }, nested { |z| [z] }

def arm(f) = 1.yield_self { f ? yield : 7 }
p arm(true) { 3 }, arm(true) { "s" }, arm(false) { "s" }

def int_eval = 1.instance_eval { yield }
def int_exec = 3.instance_exec(4) { |x| yield(x) }
p int_eval { 3 }, int_eval { "s" }
p int_exec { |v| v }, int_exec { |v| "s#{v}" }, int_exec { |v| [v] }

class Holder
  def initialize = @v = 5
  def by_then = self.then { yield @v }
  def by_eval = instance_eval { yield @v }
end
h = Holder.new
p h.by_then { |v| v * 2 }, h.by_then { |v| v.to_s }
p h.by_eval { |v| v * 2 }, h.by_eval { |v| v.to_s }, h.by_eval { |v| nil }

def seq(f) = loop { break(f ? yield : (yield; yield)) }
p seq(true) { 3 }, seq(false) { "s" }

def each_break(f) = [1, 2].each { |a| break(f ? yield(a) : a) }
p each_break(true) { |a| a }, each_break(true) { "s" }, each_break(false) { "s" }

def while_break(f)
  x = while true
    break(f ? yield : 9)
  end
  x
end
p while_break(true) { 3 }, while_break(true) { "s" }, while_break(false) { "s" }

def early(f)
  1.then do
    next yield if f
    yield
  end
end
p early(true) { 3 }, early(false) { "s" }

def operand = 1.instance_eval { yield } + 1
p operand { 1 }, operand { 2.5 }

# A block with both a `next yield` and a yield for its tail, handed to a
# method that yields.
def keep(a)
  r = yield(a)
  r
end
def both(x) = keep(x) { |v| next yield(v) if v > 1; yield(v) }
def outer(x) = both(x) { |v| next yield(v) if v == 5; yield(v) }
def or_nil(x) = keep(x) { |v| next nil if v > 1; yield(v) }
p both(3) { |x| x * 2 }, both(1) { |x| x.to_s }
p outer(5) { |x| x }, outer(1) { |x| x.to_f }, outer(2) { |x| "s#{x}" }
p or_nil(3) { |x| x }, or_nil(1) { |x| x }, or_nil(1) { |x| x.to_s }

def least(a) = a.min_by { |x| next yield(x) if x > 1; yield(x) }
def flat(a) = a.flat_map { |x| next yield(x) if x > 1; yield(x) }
p least([3, 1, 2]) { |x| -x }, least([3, 1, 2]) { |x| x.to_s }, least([3, 1]) { |x| x * 1.5 }
p flat([3, 1]) { |x| [x, x] }, flat([3, 1]) { |x| x.to_s }

# A nil site beside an Integer one keeps its nil through `itself`.
def same = yield.itself.to_s
def text = "#{1.instance_eval { yield }}"
def list = [(1; yield).itself]
p same { 3 }, same { nil }
p text { 3 }, text { nil }
p list { 3 }, list { nil }

# A `next yield` that is one arm of the block's last expression.
def arm_next(x) = keep(x) { |v| v == 1 ? (next yield(v)) : yield(v) }
def if_next(a) = a.map { |v| if v == 1 then next yield(v) else [yield(v)] end }
def case_next(a) = a.map { |v| case v when 1 then next(yield(v)) when 2 then next else yield(v) end }
def and_next(a) = a.select { |v| v == 1 && (next yield(v)) }
p arm_next(1) { |v| v }, arm_next(2) { |v| v }, arm_next(1) { |v| v.to_s }, arm_next(1) { nil }
p if_next([1, 2]) { |v| v }, if_next([1, 2]) { "s" }
p case_next([1, 2, 3]) { |v| v }, case_next([1, 2, 3]) { :s }, case_next([1, 3]) { |v| v * 1.5 }
p and_next([1, 2]) { |v| v }, and_next([1, 2]) { nil }
def inner_next(a) = a.map { |v| x = (v == 1 ? (next yield(v)) : 5); x + 1 }
p inner_next([1, 2]) { |v| v }, inner_next([1, 2]) { "s" }

# ...and a nil through a safe call that answers its receiver.
def safe_dup = yield&.dup
def safe_list = [yield&.freeze, yield&.clone]
p safe_dup { 3 }, safe_dup { nil }, safe_list { 1.5 }, safe_list { nil }
