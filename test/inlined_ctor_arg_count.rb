# A constructor spliced at its `new` (its initialize yields, or calls the
# super of a builtin class) checks its arguments as any method does.
def try
  p yield
rescue ArgumentError => e
  puts e.message
end

class Y
  attr_reader :a
  def initialize(a, b = 2, k: 3)
    @a = [a, b, k]
    yield a if block_given?
  end
end

try { Y.new(1) { |x| p x }.a }
try { Y.new(1, 5, k: 6) { |x| p x }.a }
try { Y.new { |x| p x }.a }
try { Y.new((puts "one"; 1), 2, (puts "three"; 3)) { |x| p x }.a }
try { Y.new(1, z: 1) { |x| p x }.a }
k = Y
try { k.new(1, 2, 3) { }.a }

class Z < Y; end
try { Z.new { }.a }
try { Z.new(4) { }.a }

class R
  def initialize(k:) = yield(k)
end
try { R.new(k: 1) { |x| p x }.class }
try { R.new { }.class }
try { R.new(1) { }.class }

class T < Time
  def initialize(m, d = 1) = super(1999, m, d)
end
try { T.new(3).month }
try { T.new(3, 4).day }
try { T.new(3, 4, 5).day }
try { T.new.day }

class A < Array
  def initialize(n) = super(n, 0)
end
try { A.new(2) }
try { A.new(2, 1) }

class S < String
  def initialize(s) = super(s * 2)
end
try { S.new("ab") }
try { S.new }
