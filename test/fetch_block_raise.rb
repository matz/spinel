# `h.fetch(k) { raise ... }` is the element or raises: the block never gives the call a value.
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end

# each kind of Hash and Array
t { { 1 => 2 }.fetch(1) { raise "a" } }
t { { 1 => 2 }.fetch(3) { raise "a" } }
t { { "a" => "b" }.fetch("a") { |k| raise KeyError, k } + "x" }
t { { "a" => "b" }.fetch("z") { |k| raise KeyError, "no #{k}" } }
t { { a: 1.5 }.fetch(:a) { raise } * 2 }
t { { a: [1, 2] }.fetch(:a) { raise "n" }.sum }
t { { a: [1, 2] }.fetch(:b) { raise "n" } }
t { { 1 => nil, 2 => 3 }.fetch(1) { raise "n" } }
t { { 1 => nil, 2 => 3 }.fetch(2) { raise "n" } }
t { { 1 => 2, 2 => "x" }.fetch(2) { raise "n" } }
t { { a: true }.fetch(:a) { raise } }
t { { a: :b }.fetch(:c) { |k| raise k.inspect } }
t { [1, 2].fetch(1) { raise "a" } }
t { [1, 2].fetch(-1) { raise "a" } }
t { [1, 2].fetch(9) { |i| raise IndexError, "no #{i}" } }
t { ["a"].fetch(0) { raise "a" } << "q" }
t { ["a"].fetch(4) { raise "a" } }
t { [1.5].fetch(0) { raise "a" } }
t { [[1], [2]].fetch(1) { raise "a" } << 3 }
t { [1, nil].fetch(1) { raise "a" } }
t { [1, nil].fetch(0) { raise "a" } }
t { [1, "s"].fetch(1) { raise "a" } }
t { [:a].fetch(7) { raise "a" } }

# the element itself is answered, not a copy
names = { "a" => +"b" }
s = names.fetch("a") { raise "x" }
s << "c"
p names
a = [+"q"]
a.fetch(0) { raise "x" } << "r"
p a

# a block that returns, breaks, throws, or gives a value to next
def jump_f(h, k)
  v = h.fetch(k) { return -1 }
  v + 1
end
t { jump_f({ 1 => 2 }, 1) }
t { jump_f({ 1 => 2 }, 5) }
def jump_g(h, k) = h.fetch(k) { break "brk" }
t { jump_g({ 1 => 2 }, 1) }
t { jump_g({ 1 => 2 }, 5) }
def jump_n(h, k) = h.fetch(k) { |x| next "nx" if x > 3; raise "low" }
t { jump_n({ 1 => 2 }, 1) }
t { jump_n({ 1 => 2 }, 5) }
t { jump_n({ 1 => 2 }, 3) }
def jump_c(h, k) = h.fetch(k) { throw :d, "thrown" }
t { catch(:d) { jump_c({ 1 => 2 }, 5) } }
t { catch(:d) { jump_c({ 1 => 2 }, 1) } }
def jump_x(h, k) = h.fetch(k) { exit 4 }
t { jump_x({ 1 => 2 }, 1) }

# arms that all raise, and arms of which one gives a value
def arm_f(h, k) = h.fetch(k) { |x| if x > 5 then raise "big" else raise "small" end }
t { arm_f({ 1 => 2 }, 1) }
t { arm_f({ 1 => 2 }, 7) }
t { arm_f({ 1 => 2 }, 4) }
def arm_g(h, k) = h.fetch(k) { |x| x > 5 ? raise("big") : 0 }
t { arm_g({ 1 => 2 }, 7) }
t { arm_g({ 1 => 2 }, 4) }
def arm_c(h, k)
  h.fetch(k) { |x| case x when 4 then raise "four" when 5 then return 55 else raise "else" end }
end
t { arm_c({ 1 => 2 }, 4) }
t { arm_c({ 1 => 2 }, 5) }
t { arm_c({ 1 => 2 }, 6) }
def arm_m(h, k) = h.fetch(k) { |x| raise "m" if x > 5 }
t { arm_m({ 1 => 2 }, 4) }
t { arm_m({ 1 => 2 }, 6) }

# begin, rescue and ensure in the block
def begin_f(h, k)
  h.fetch(k) do
    begin
      raise "in"
    rescue => e
      raise ArgumentError, e.message + "2"
    ensure
      puts "ens"
    end
  end
end
t { begin_f({ 1 => 2 }, 1) }
t { begin_f({ 1 => 2 }, 3) }
def begin_g(h, k)
  h.fetch(k) do
    raise "in"
  rescue
    "rescued"
  end
end
t { begin_g({ 1 => 2 }, 1) }
t { begin_g({ 1 => 2 }, 3) }

# ENV, a read of a read, and the result written again
t { ENV.fetch("PATH") { raise "no" }.class }
t { ENV.fetch("NOPE_X") { |k| raise KeyError, "no #{k}" } }
t { ENV.fetch("NOPE_X") { |k| k + "1" } }
C = { a: { b: 3 } }.freeze
t { C.fetch(:a) { raise "a" }.fetch(:b) { raise "b" } + 1 }
t { C.fetch(:a) { raise "a" }.fetch(:z) { raise "b" } + 1 }
t { C.fetch(:z) { raise "a" }.fetch(:z) { raise "b" } }
t { { 1 => 2 }.fetch({ 5 => 6 }.fetch(7) { raise "inner" }) { raise "outer" } }
t { { 1 => 2 }.fetch(3) { { 5 => 6 }.fetch(3) { raise "deep" } } }
def write_f(h, k)
  x = h.fetch(k) { raise "r" }
  x = "str" if x > 5
  x
end
t { write_f({ 1 => 2 }, 1) }
t { write_f({ 1 => 9 }, 1) }

# the left side of an `&&` is the value when it is false or nil
def and_f(h, k, f) = h.fetch(k) { f && raise("and") }
def and_w(h, k, f) = h.fetch(k) { f and raise("and") }
def and_n(h, k, f) = h.fetch(k) { f ? (f && nil && raise("n")) : (f && raise("m")) }
def and_a(a, i, f) = a.fetch(i) { f && raise("arr") }
def and_s(h, k, f) = h.fetch(k) { f && raise("str") }
def and_r(h, k, f) = h.fetch(k) { f && (return 77) }
def or_f(h, k, f) = h.fetch(k) { f || raise("or") }
[false, nil, true].each do |f|
  [1, 9].each do |k|
    t { and_f({ 1 => 2 }, k, f) }
    t { and_w({ 1 => 2 }, k, f) }
    t { and_n({ 1 => 2 }, k, f) }
    t { and_a([4, 5], k, f) }
    t { and_s({ 1 => "a" }, k, f) }
    t { and_r({ 1 => 2 }, k, f) }
    t { or_f({ 1 => 2 }, k, f) }
  end
end

# an arm that calls a helper which only ever raises there, of another type, beside a bare return
def check(v)
  raise "check" unless v
  "checked"
end
def help_a(a, k) = a.fetch(k) { begin; return; rescue; check(false); end }
def help_b(a, k) = a.fetch(k) { k > 9 ? (return) : ((begin; check(false); rescue; raise "x"; end)) }
def help_c(a, k) = a.fetch(k) { (begin; check(false); ensure; puts "e"; end) || return }
def help_d(a, k) = a.fetch(k) { puts "lead"; begin; return; rescue; check(false); end }
[[7, 8], [1.5, 2.5]].each { |a| p a.size }
[1, 5, 12].each do |k|
  t { help_a([7, 8], k) }
  t { help_b([7, 8], k) }
  t { help_c([7, 8], k) }
  t { help_d([7, 8], k) }
end
def help_f(a, k) = a.fetch(k) { begin; return; rescue; check(false); end }
t { help_f([1.5], 0) }
t { help_f([1.5], 3) }

# a redo runs the block again
def redo_a(a, k)
  n = 0
  a.fetch(k) { n += 1; redo if n < 3; puts n; return }
end
def redo_b(a, k)
  n = 0
  a.fetch(k) { n += 1; redo if n < 3; begin; raise "q"; rescue; check(false); end }
end
def redo_c(h, k)
  n = 0
  h.fetch(k) { n += 1; redo if n < 3; raise "n#{n}" }
end
[1, 5].each do |k|
  t { redo_a([7, 8], k) }
  t { redo_b([7, 8], k) }
  t { redo_c({ 1 => 2 }, k) }
end
