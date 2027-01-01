def attempt
  p yield
rescue TypeError => e
  p e.message
end

def zip(k)
  a = [1, 2]
  f = [1.5, 2.5]
  s = %w[a b]
  m = [1, "b"]
  attempt { a.zip(a[k..]) }
  attempt { a.zip(f, a[k..]) }
  attempt { a.zip(a[k..]) { |x, y| p [x, y] } }
  attempt { a.zip(a[k..]) { |row| p row } }
  attempt { f.zip(f[k..]) }
  attempt { s.zip(s[k..]) }
  attempt { m.zip(m[k..]) }
end

zip(9)
zip(2)
zip(1)

def second
  puts "second"
  [1, 2]
end
a = [1, 2]
attempt { a.zip(a[9..], second) }

# a nil argument is asked for #each only where the receiver has a row
def attempt_zip
  p yield
rescue TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
def ie(n) = n > 0 ? [1, 2] : []
def se(n) = n > 0 ? %w[a b] : []
def fe(n) = n > 0 ? [1.5] : []
def pe(n) = n > 0 ? [1, :a] : []
n = ARGV.size
a = ie(n); s = se(n); f = fe(n); m = pe(n)
x = ie(1)
attempt_zip { a.zip(a[1..]) }
attempt_zip { s.zip(s[1..]) }
attempt_zip { f.zip(f[1..]) }
attempt_zip { m.zip(m[1..]) }
attempt_zip { [].zip(x[9..]) }
attempt_zip { a.zip(x[9..], x[9..]) }
attempt_zip { a.zip(x, x[9..]) }
attempt_zip { a.zip(x[9..]) { |u, v| p u }; :a }
attempt_zip { s.zip(s[1..]) { |u| p u }; :b }
attempt_zip { a.zip(x[9..], x[9..]) { |u| p u }; :c }
attempt_zip { x.zip(x[9..]) }
attempt_zip { x.zip(x, x[9..]) }
attempt_zip { x.zip(x[9..]) { }; :d }
attempt_zip { x.zip(x, x[9..]) { }; :e }
attempt_zip { x.zip(x[9..], x) }
attempt_zip { a.zip(1..) }
attempt_zip { a.zip([1].each) }
attempt_zip { a.zip(1..3, x[9..]) }
attempt_zip { x.zip(1..3, x[9..]) }
attempt_zip { x.zip(x[1..], [5].each) }
attempt_zip { x.zip(x[2..]) }
attempt_zip { [].zip(nil) }
attempt_zip { a.zip(nil, nil) }
attempt_zip { a.zip(nil) { }; :f }
attempt_zip { [1].zip(nil) }
boxed = [nil, [1]][n]
attempt_zip { a.zip(boxed) }
attempt_zip { x.zip(boxed) }
attempt_zip { [x, 1][n].zip(boxed) }
# Enumerable#zip, unlike Array#zip, asks each argument up front
attempt_zip { (0...n).zip(nil) }
attempt_zip { {}.zip(nil) }
attempt_zip { [].each.zip(nil) }
attempt_zip { (0...n).zip(nil) { |v| p v } }
attempt_zip { (0...n).zip(x[9..]) }
# a method copied from a module, or an instance_eval body, keeps the Array's way
module ZipPairs
  def pairs(a) = a.zip(a[1..])
end
class Zipper
  include ZipPairs
end
attempt_zip { Zipper.new.pairs([1].drop(1)) }
attempt_zip { [1].drop(1).instance_eval { zip(self[1..]) } }
# every argument runs before the nil one raises, a saved local too
def zip_second = (puts "second"; [1])
missing = x[9..]
attempt_zip { x.zip(missing, zip_second) }
attempt_zip { x.zip(missing, (puts "scalar"; 5)) }
attempt_zip { [].zip(missing, zip_second) }

# a later argument of any other class runs before the missing slice is refused
def later_args
  a = [1, 2]
  missing = a[9..]
  [
    -> { a.zip(missing, (puts "float"; 1.0)) },
    -> { a.zip(missing, (puts "nil"; nil)) },
    -> { a.zip(missing, (puts "true"; true)) },
    -> { a.zip(missing, (puts "symbol"; :s)) },
    -> { a.zip(missing, puts("puts")) },
  ].each do |call|
    call.call
  rescue TypeError => e
    puts e.message
  end
end
later_args

# a boxed receiver that holds an empty Array asks a nil operand nothing
def boxed_receivers
  missing = [1][9..]
  [[], [1], (1...1), {}].each do |v|
    [
      -> { v.zip(missing) },
      -> { v.zip(missing) { |a, _b| p a } },
      -> { v.zip(nil) },
      -> { v.zip(missing, [2]) { |a, _b, _c| p a } },
    ].each do |call|
      p call.call
    rescue TypeError => e
      puts e.message
    end
  end
end
boxed_receivers

# a number that may be nil, beside an Array that may be
ints = [1, 2]
floats = [1.5, 2.5]
from = ARGV.size
try = lambda do |&b|
  p b.call
rescue TypeError => e
  puts e.message
end
try.call { ints.drop(2).zip(ints[from..], ints[from + 9]) }
try.call { ints.zip(ints[from..], ints[from + 9]) }
try.call { ints.drop(2).zip(ints[from..], floats[from + 9]) }
try.call { ints.zip(ints[from..], floats[from + 9]) }
try.call { ints.zip(ints[from..], ints[from]) }
try.call { ints.zip(floats[from..], floats[from]) }
try.call { ints.drop(2).zip(ints[from + 9..], ints[from + 9]) { |row| p row } }
