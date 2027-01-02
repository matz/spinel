# frozen_string_literal: true
# User global variables in LIR: scalar and pointer reads/writes, op-assign,
# defined?($g) gvdef_ flags, LIR_STAYS ordering across collecting calls,
# GC rooting of pointer globals, and refusal of special/runtime globals.

$acc = 0
$tag = "start"
$head = nil

class Node
  attr_reader :v, :nxt
  def initialize(v, nxt)
    @v = v
    @nxt = nxt
  end
end

def mk(v, n) = Node.new(v, n)

def bump_acc(d)
  $acc += d
  $acc
end

def read_acc_across_call(d)
  old = $acc
  bump_acc(d)
  old * 100 + $acc
end

def set_tag(s)
  $tag = s
  $tag
end

def push_head(n)
  old = $head
  $head = mk(n, old)
  $head
end

def mark_fresh(v)
  $late = v
  $late
end

# Special/runtime globals must be refused by LIR.
def read_rs
  $/
end

p defined?($acc), defined?($late)
p bump_acc(5), read_acc_across_call(3), $acc, defined?($acc)
p set_tag("mid"), $tag
p mark_fresh(99), defined?($late), $late
p read_rs

i = 0
while i < 300
  push_head(i)
  set_tag(i % 2 == 0 ? "a" : "b")
  i += 1
end
p $head.v, $head.nxt.v, $tag
