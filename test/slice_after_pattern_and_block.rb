# slice_after takes a pattern or a block; given both it is CRuby's
# ArgumentError, whatever the receiver, and slice_before counts its arguments
def t
  p yield
rescue ArgumentError, NoMethodError, ZeroDivisionError => e
  puts "#{e.class}: #{e.message}"
end
def k(x) = x
k("a")
class C
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
t { [1, 2].slice_after(2) { true } }
t { %w[a b].slice_after(/a/) { true } }
t { (1..2).slice_after(2) { true } }
t { {a: 1}.slice_after(2) { true } }
t { [1, 2].each.slice_after(2) { true } }
t { C.new.slice_after(2) { true } }
t { Struct.new(:a).new(1).slice_after(2) { true } }
t { [1, 2].slice_after(2, &:even?) }
t { [1, 2].tap { print "receiver, " }.slice_after((print "argument, "; 2)) { print "never" } }
t { k([1, 2]).slice_after(2) { true } }
t { k({a: 1}).slice_after(2) { true } }
t { k(1..2).slice_after(2) { true } }
t { k(5).slice_after(2) { true } }
t { [1, 2].slice_before(2) { true } }
t { [1, 2, 3].slice_after(2, &nil).to_a }
t { [1, 2, 3].slice_after(2).to_a }
t { [1, 2, 3].slice_after { |x| x == 2 }.to_a }
# an operand that raises does so first
z = 0
t { [1 / z].slice_after(2) { true } }
t { [1, 2].slice_after(1 / z) { true } }
t { k([1 / z]).slice_after(2) { true } }
