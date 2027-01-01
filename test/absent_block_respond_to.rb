# A `&blk` of a call with no block is nil, and answers respond_to? as nil does

def each_item(list, &blk)
  blk.call(list.size) if blk.respond_to?(:call)
  :done
end
p each_item([1])
p each_item([1]) { |n| p n }
def given(&blk) = p(blk.respond_to?(:call), blk.nil?)
given
given { 1 }

def a(&b) = [b.respond_to?(:call), b.respond_to?(:arity), b.respond_to?(:to_s), b.respond_to?(:nope), b.respond_to?(:nil?), b.respond_to?(:to_a)]
p a, a { 1 }
def b(x, &b)
  return b.call(x) if b.respond_to?(:call)
  c(x, &b)
end
def c(x, &b) = b.respond_to?(:to_proc) ? b.to_proc.call(x) : x
p b(1), b(2) { |v| v * 2 }, c(3), c(4) { |v| v * 3 }
class K
  def initialize(&b) = @b = b
  def go = @b.respond_to?(:call) ? @b.call : :none
end
p K.new.go, K.new { 7 }.go

def ia(f, &b) = [b.respond_to?(:call, f), b.respond_to?(:puts, f), b.respond_to?(:puts, true), b&.respond_to?(:call)]
p ia(true), ia(false), ia(true) { 1 }, ia(false) { 1 }
def opt(cb = nil, &blk)
  cb ||= blk
  return :none unless cb.respond_to?(:call)
  cb.call(2)
end
p opt, opt(->(x) { x * 3 }), opt { |x| x * 4 }
def cs(&b)
  case
  when b.respond_to?(:curry) then :proc
  else :nil
  end
end
p cs, cs { 1 }
p proc { 1 }.respond_to?(:call), ->(x) { x }.respond_to?(:zork)
class Proc
  def mine = 1
end
def rm(&b) = b.respond_to?(:mine)
p rm, rm { 2 }
def wh(&b)
  n = 0
  n += 1 while b.respond_to?(:call) && n < 3
  n
end
p wh, wh { 1 }
