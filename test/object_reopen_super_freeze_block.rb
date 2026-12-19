# spinel: int64
# A super(&blk) in a reopened Object#freeze evaluates the block argument and
# then freezes once, for a typed receiver, a boxed one and self.

def side
  puts "side"
  nil
end

$c = []

class Object
  def freeze
    $c << self.class
    super(&side)
    self
  end
end

class K; end
k = K.new
p k.freeze.equal?(k), k.frozen?

b = [K.new, 1].first
p b.freeze.frozen?
n = [K.new, 1].last
p n.freeze

class Object
  def frz2 = freeze
end
p K.new.frz2.frozen?

# A boxed value of a builtin class runs the reopened freeze, but for a String,
# an Array and a Hash, which have their own.
$c.clear
e = [K.new, 1].first; e.freeze
e = ["s".dup, 1].first; e.freeze
e = [[1], 1].first; e.freeze
e = [{a: 1}, 1].first; e.freeze
e = [1..2, 1].first; e.freeze
e = [Time.at(0), 1].first; e.freeze
e = [RuntimeError.new("e"), 1].first; e.freeze
e = [proc {}, 1].first; e.freeze
e = [/r/, 1].first; e.freeze
e = [1.5, 1].first; e.freeze
p $c

# The same for a block parameter over a mixed row; KF has its own freeze.
St = Struct.new(:a)
class KF
  def freeze
    $c << :kf
    self
  end
end
$c.clear
vals = [K.new, 1, 2**70, 1.5, :s, nil, true, false, "s".dup, [1], {a: 1}, 1..2, Time.at(0), proc {}, /r/,
        RuntimeError.new("e"), St.new(1), KF.new, 3r, Complex(1, 2)]
vals.each { |v| v.freeze }
p $c
p vals.map(&:frozen?)

# An instance of a program subclass of Module has Module's freeze, and a
# Thread::Queue has its own, which raises.
class MyM < Module; end
$c.clear
[MyM.new, 1].each { |v| v.freeze }
m = [MyM.new, 1].first; m.freeze
p $c
$c.clear
q = Thread::Queue.new
[q, 1].each(&:freeze) rescue p $!.class
[1, Thread::SizedQueue.new(1)].each { |v| v.freeze } rescue p $!.class
e = [q, 1].first
(e.freeze rescue p $!.class)
p $c
