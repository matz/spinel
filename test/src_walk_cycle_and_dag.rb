# Exercises SrcWalk VoMemo across mutual recursion (Tarjan SCC cycle safety)
# and diamond DAGs for both Array and Hash source widening.
def cyc_a(n)
  n <= 0 ? [1] : cyc_b(n - 1)
end

def cyc_b(n)
  n <= 0 ? [2] : cyc_a(n - 1)
end

a = cyc_a(ARGV.size + 2)
a << "ok"
p a

def h_leaf_a = { "a" => 1 }
def h_leaf_b = { "b" => 2 }
def h_mid(k) = k == 0 ? h_leaf_a : h_leaf_b
def h_top(k) = k < 2 ? h_mid(k) : h_mid(k - 2)

h0 = h_top(0)
h0[99] = "x"
p h0["a"], h0[99]

h1 = h_top(1)
h1[88] = "y"
p h1["b"], h1[88]

class FiveIvarRing
  def initialize
    @a = [1]
    @b = @a
    @c = @b
    @d = @c
    @e = @d
    @a = @e
  end

  def get_a
    @a
  end

  def get_e
    @e
  end
end

ring = FiveIvarRing.new
ring.get_e << "ok"
p ring.get_a

class CycleMemoBox
  def initialize
    @a = [1]
    @a = produce
  end

  def produce
    @a
  end

  def wrap
    produce
  end

  def get(flag)
    flag ? @a : wrap
  end
end

cbox = CycleMemoBox.new
cbox.get(ARGV.size == 99) << "ok"
p cbox.produce
