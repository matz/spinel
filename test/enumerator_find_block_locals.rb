# find, detect and take_while of an Enumerator pull the elements until
# StopIteration, which leaves the block's frame by a longjmp: a local the
# block writes keeps its value when the walk runs to the end.
def count_find
  n = 0
  [1, 2, 3].each.find { |x| n += 1; false }
  n
end

def count_detect
  n = 0
  found = [1, 2, 3].each.detect { |x| n += 1; false }
  [n, found]
end

def count_take_while
  n = 0
  taken = [1, 2, 3].each.take_while { |x| n += 1; true }
  [n, taken]
end

def stops_early
  n = 0
  found = [1, 2, 3].each.find { |x| n += 1; x == 2 }
  [n, found]
end

def ifnone
  n = 0
  found = [1, 2].each.find(-> { :none }) { |x| n += x; false }
  [n, found]
end

def several
  a = b = 0
  s = ""
  f = 0.5
  last = nil
  [1, 2].each.find { |x| a, b = x, x * 2; s += x.to_s; f += x; last = [x]; false }
  [a, b, s, f, last]
end

def two_params
  n = 0
  [4, 5].each_with_index.find { |x, i| n += x * i; false }
  n
end

def nested
  n = 0
  [1, 2].each.find { |x| [3, 4].each.find { |y| n += 1; false }; false }
  n
end

def in_a_loop
  total = 0
  3.times do
    n = 0
    [1, 2].each.take_while { |x| n += x; true }
    total += n
  end
  total
end

def in_a_proc
  pr = proc { n = 0; [1, 2, 3].each.find { |x| n += 1; false }; n }
  pr.call
end

p count_find, count_detect, count_take_while, stops_early, ifnone
p several, two_params, nested, in_a_loop, in_a_proc

# the block of a yielding method called from the walk's block
def each_found
  n = 0
  [1, 2].each.find { |x| n += 1; yield x; false }
  n
end

def yielded
  k = 0
  r = each_found { |x| k += x }
  [k, r]
end

def forwards(&blk)
  [1, 2, 3].each.find(&blk)
end

def forwarded
  k = 0
  forwards { |x| k += x; false }
  k
end

def walk_in_a_yielded_block
  n = 0
  each_found { |z| [1, 2].each.take_while { |x| n += z; true } }
  n
end

p yielded, forwarded, walk_in_a_yielded_block

class Tree
  def each_node
    return to_enum(:each_node) unless block_given?
    yield 1
    yield 2
  end
end

n = 0
Tree.new.each_node.find { |x| n += x; false }
p n
n = 0
Enumerator.new { |y| y << 1; y << 2 }.take_while { |x| n += x; true }
p n
n = 0
(1..3).each.find { |x| n += x; false }
p n
