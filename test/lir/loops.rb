# A jump in a loop's own test is that loop's, and a root frame only one arm
# needs is not set up for the others.
class Foo
  attr_reader :n
  def initialize(n)
    @n = n
  end
end

def mk(n) = Foo.new(n)
def n_of(a) = a ? 1 : 0
def two(a, b) = a && b ? n_of(a) + n_of(b) : 0

def break_in_test(n)
  i = 0
  s = 0
  while i < n
    i += 1
    while (i == 2 ? break : false)
      s += 100
    end
    s += 1
  end
  s
end

def break_in_test_with_body(n)
  i = 0
  s = 0
  while i < n
    i += 1
    j = 0
    while (j > i ? break : j < 5)
      j += 1
      s += 10
    end
    s += 1
  end
  s
end

def next_in_test(n)
  i = 0
  s = 0
  while i < n
    i += 1
    j = 0
    while (j += 1; next if j == 2; j < 5)
      s += 10
    end
    s += 1
  end
  s
end

def until_break(n)
  s = 0
  until n == 0
    until (s > 50 ? break : n % 3 == 0)
      s += 7
      n -= 1
    end
    n -= 1 if n > 0
    s += 1
  end
  s
end

def break_outermost(n)
  s = 0
  while (n == 3 ? break : n > 0)
    s += n
    n -= 1
  end
  s
end

def cold_pair(n)
  return 1 if n < 2
  return two(mk(n), mk(n + 1)) if n == 9
  cold_pair(n - 1) + cold_pair(n - 2)
end

def pair_in_loop(n, wanted)
  s = 0
  if wanted
    while n > 0
      s += two(mk(n), mk(n + 1))
      n -= 1
    end
  end
  s
end

def param_after_cold(a, n)
  return n_of(a) if n < 5
  s = two(mk(n), mk(n)) if n > 7
  n_of(a) + (n > 7 ? 1 : 0)
end

def param_written(a, n)
  a = mk(n) if n > 3
  b = mk(n + 1)
  two(a, b)
end

p break_in_test(3), break_in_test_with_body(4), next_in_test(3), until_break(20)
p break_outermost(6), break_outermost(2)
p cold_pair(15), pair_in_loop(50, true), pair_in_loop(50, false)
p param_after_cold(mk(1), 3), param_after_cold(mk(1), 6), param_after_cold(mk(1), 9), param_after_cold(nil, 9)
p param_written(nil, 3), param_written(nil, 4), param_written(mk(2), 1)

# Spliced block with a block-local reset marker (`reset_blk > 0`, emitted by
# `Foo.class_exec`) must reset pointer block-locals on each iteration (refused
# by Step 1).
def count_reset_blk(n, b)
  s = 0
  i = 0
  while i < n
    Foo.class_exec(b) do |v; x|
      if x.nil?
        s += 1
        x = v
      end
    end
    i += 1
  end
  s
end
p count_reset_blk(3, mk(7))
