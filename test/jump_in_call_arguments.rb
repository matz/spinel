# A break, next or redo in a call's arguments, receiver or block-pass binds
# to the loop or block around the call: the call's own block holds only its
# body. The same holds for a for's collection.
def blk_call(a) = yield(a)
def kw_call(k:) = yield(k)

v = [1, 2, 3].each { |x| blk_call(x > 1 ? (break x * 10) : x) { |y| y } }
p v
u = [1, 2, 3].map { |x| blk_call(x > 2 ? (break :out) : x) { |y| y + 1 } }
p u
vals = [1, "two", 3.0]
p([0, 1, 2].map { |i| blk_call(i > 0 ? (break vals[i]) : i) { |y| y } })
p([1, 2, 3].each { |x| kw_call(k: x > 1 ? (break x + 100) : x) { |y| y } })
pr = proc { |y| y }
p([1, 2, 3].each { |x| blk_call(x, &(x > 1 ? (break 77) : pr)) })
p(5.times { |x| blk_call(x > 2 ? (break x) : x) { |y| y } })
p(3.times.map { |x| blk_call(x > 0 ? (break "b") : x) { |y| y } })
p(%w[a b c].each_with_index { |s, i| blk_call(i > 0 ? (break s * 2) : s) { |y| y } })

def twice; yield 1; yield 2; :done; end
p(twice { |x| blk_call(x > 1 ? (break x * 9) : x) { |y| y } })

# two levels, and the jump under && / || and in both operands of one statement
p([1, 2].map { |o| [1, 2, 3].each { |x| blk_call(x > o ? (break o * 100) : x) { |y| y } } })
p([1, 2, 3].each { |x| blk_call(x > 1 && (break x + 1)) { |y| y } })
p([1, 2, 3].each { |x| blk_call(x < 2 || (break x + 2)) { |y| y } })
p([1, 2, 3].each { |x| blk_call(x == 2 ? (break :a) : x) { |y| y } + blk_call(x == 3 ? (break :b) : x) { |y| y } })

# in a case arm (an Integer case lowers to a C switch), under ensure, in tail position
r = [1, 2, 3].each do |i|
  case i
  when 1 then blk_call(i) { |y| y }
  when 2 then blk_call(i > 1 ? (break i * 100) : i) { |y| y }
  end
end
p r
i = 0
r = while true
  i += 1
  case i
  when 1 then blk_call(i) { |y| y }
  when 2 then blk_call(i > 1 ? (break i * 100) : i) { |y| y }
  end
end
p r
log = []
v = [1, 2, 3].each do |x|
  begin
    blk_call(x > 1 ? (break x) : x) { |y| log << y }
  ensure
    log << :e
  end
end
p v, log
p([1, 2, 3].map { |x| y = x; blk_call(y > 2 ? (break [:t, y]) : y) { |z| z * 2 } })
p([1, 2, 3].each { |x| blk_call(x > 1 ? (break x) : x) { |y| while false; end; y } })

class K
  define_method(:go) { |x| [1, 2, 3].each { |e| blk_call(e > x ? (break e) : e) { |y| y } } }
end
p K.new.go(1)

# a next in the arguments of a call to a yielding method of the program's
def coll; [yield(1), yield(2)]; end
p(coll { |x| blk_call(x > 1 ? (next x * 3) : x) { |y| -y } })

# a break in the arguments of a call whose own block also breaks leaves
# the loop or block around the call, not the call
def f(v); yield v; end
i = 0
r = while true
  i += 1
  f(i > 2 ? (break :outer) : i) { |y| break :inner if y == 1; y }
end
p r, i
i = 0
r = while i < 5
  i += 1
  f(i > 2 ? (break :outer) : i) { |y| break :inner if y == 1; y }
end
p r, i
p([1, 2, 3].each { |x| f(x > 2 ? (break :outer) : x) { |y| break :inner if y == 1; y } })
p([2, 3].each { |x| f(x > 2 ? (break :outer) : x) { |y| break :inner if y == 1; y } })

# a break in a for's collection leaves the block around the for
p([1].each { for a in (break 3; [1]); end })
# (an Enumerator's block, whose value the for is: its collection)
en = [1, 2].each
p(en.map { for x in (break 7; []); end })
p(en.map { |y| for x in (y == 2 ? (break :b) : [y]); end })
p(en.select { |y| for x in (y > 1 ? (next nil) : [y]); end })
p(en.map { |y| for x in [y]; end })
p([1, 2].map { |o| en.map { |y| for x in (y > o ? (break o * 10) : [y]); end } })

# a super call's block does bind its break
class SC; def m; yield; :a; end; end
class SD < SC; def m = [1, 2].map { |x| super() { next x * 3 } }; end
p SD.new.m

# a `next` in a String op-assign's operand inside a Fiber body leaves the body
def fiber_op(flag) = Fiber.new { s = +"a"; s *= (next 7 if flag; 2); s }.resume
p fiber_op(true), fiber_op(false)

# a jump arm beside an arm of another C type takes that arm's type
def one(a) = a
p([1, 2, 3].map { |x| blk_call(x, &(x > 1 ? (next :n) : pr)) })
p([1, 2, 3].each { |x| one(x > 1 ? (break 1) : [x]) })
p([1, 2, 3].map { |x| one(x > 2 ? (next nil) : { x => x }) })
p([1, 2, 3].each { |x| one(x == 1 ? [x] : x == 2 ? (break :mid) : [0]) })
p([1, 2, 3].each { |x| one(x > 1 ? (x += 1; break x) : x.to_s) })
