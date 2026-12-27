# gsub with a pattern of the wrong class and no block, byteindex with a
# needle that is no String, and slice with a Float or an Array on a boxed
# String.
def t
  p yield
rescue TypeError, FrozenError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

s = "hello 5"
b = [s, 1][0]

t { s.gsub(5).class }
t { b.gsub(5) }
t { s.gsub(nil).class }
t { s.gsub(5).to_a }
t { b.gsub(5).to_a }
t { b.gsub(nil).next }
t { s.sub(5) }

t { s.byteindex(5) }
t { b.byteindex(5) }
t { s.byteindex(nil) }
t { b.byteindex([1], 1) }
t { s.byterindex(5) }
t { b.byterindex(:l) }
t { b.byteindex("l") }
t { b.byteindex("l", 3) }

t { b.slice(1.5) }
t { b.slice(-1.5) }
t { b.slice([1]) }
t { b.slice(1) }
t { b.slice(1..2) }

f = ["hello".dup.freeze, 1][0]
t { f.gsub!(5) }
t { f.gsub!(5, "x") }
t { f.gsub!(nil, "x") }

# gsub! with no block refuses a frozen String that is not boxed, and a Range is no needle
h = "abc".dup
h << "d"
h.freeze
t { "hello".dup.freeze.gsub!(5).class }
t { "hello".dup.freeze.gsub!("l").class }
t { h.gsub!(/b/).class }
t { "hello".dup.gsub!("l").to_a }
t { "hello".byteindex(1..2) }
t { "hello".byterindex(1..2) }

# gsub! judges a frozen receiver after the pattern has run, and again when its Enumerator is walked
t { w = "abc".dup; e = w.gsub!(nil); w.freeze; e.each {} }
t { u = ["abc".dup, 1][0]; e = u.gsub!(5); u.freeze; e.next }
t { "hello".dup.freeze.gsub!([puts("pattern")]) }
t { "hello".dup.freeze.gsub!((puts("pattern"); "l")) }
t { ["hello".dup.freeze, 1][0].gsub!([puts("pattern")]) }
# other types that are no needle and no pattern
t { "hello".byteindex(1.0..2.0) }
t { "hello".byterindex("a".."b") }
t { "hello".byteindex(Time.at(0)) }
t { "hello".byterindex(proc {}) }
t { "hello".byteindex(1 << 80) }
t { "hello".gsub(Time.at(0)).class }

# every argument runs before gsub! refuses a frozen receiver
def mark(v) = (puts "mark #{v}"; v)
def ran
  called = false
  begin
    yield -> { called = true }
  rescue FrozenError => e
    puts e.class
  end
  p called
end
ran { |hit| "abc".dup.freeze.gsub!((hit.(); 5)) }
ran { |hit| "abc".dup.freeze.gsub!((hit.(); "a")) }
ran { |hit| "abc".dup.freeze.gsub!([(hit.(); 1)]) }
ran { |hit| "abc".dup.freeze.gsub!({ "a" => (hit.(); 1) }) }
ran { |hit| "abc".dup.freeze.gsub!("a", (hit.(); "x")) }
ran { |hit| "abc".dup.freeze.gsub!("a", { "a" => (hit.(); "x") }) }
t { "abc".dup.freeze.gsub!([mark(1)]) }
t { "abc".dup.freeze.gsub!({ "a" => mark(2) }) }
t { "abc".dup.freeze.gsub!("a", mark("x")) }
# the block form refuses a frozen receiver before it looks at the pattern
t { "abc".dup.freeze.gsub!([nil, "a"][0]) {} }
t { "abc".dup.freeze.gsub!((puts("pattern"); "a")) {} }

# the receiver is held before the arguments run, the frozen check follows them
ran { |hit| ["abc".dup.freeze, 1][0].gsub!((hit.(); "a")) }
ran { |hit| ["abc".dup.freeze, 1][0].gsub!((hit.(); /a/)) }
ran { |hit| ["abc".dup.freeze, 1][0].gsub!((hit.(); ["a", 1][0])) }
ran { |hit| "abc".dup.freeze.gsub!((hit.(); "a")) }
t { s = +"abcabc"; s.gsub!((s = +"xyz"; 5)).each {}; s }
t { v = +"abcabc"; v.gsub((v = +"xyz"; "b")).to_a }
t { w = +"abcabc"; e = w.gsub!((w = +"xyz"; "b")); [e.each { "_" }, w] }
t { x = ["abcabc".dup, 1][0]; e = x.gsub!((x = +"xyz"; "b")); [e.each { "_" }, x] }
t { y = +"abc"; y.gsub!((y << "d"; "d")).to_a }
# byteindex and byterindex: the offset is converted and checked before the needle
class Off
  def initialize(v) = @v = v
  def to_int = (puts "off"; @v)
end
class Needle
  def to_str = (puts "needle"; "l")
end
def arg(x, name) = (puts "arg #{name}"; x)
mixed = ["héllo", 1][0]
t { "héllo".byteindex(arg(Needle.new, 1), arg(Off.new(0), 2)) }
t { "héllo".byterindex(arg(Needle.new, 1), arg(Off.new(5), 2)) }
t { mixed.byteindex(arg(Needle.new, 1), arg(Off.new(0), 2)) }
t { "héllo".byteindex(arg(5, 1), arg(Off.new(0), 2)) }
t { "héllo".byteindex(5, 10) }
t { "héllo".byterindex(5, -10) }
begin; "héllo".byteindex(5, 2); rescue IndexError => e; puts e.message; end
t { mixed.byteindex([5, "l"][0], 10) }
