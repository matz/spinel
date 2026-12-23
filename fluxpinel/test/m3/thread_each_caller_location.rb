# Thread.each_caller_location yields Thread::Backtrace::Location frames lazily,
# matching Kernel#caller_locations arguments and CRuby break/next/return/error rules.

p Thread.respond_to?(:each_caller_location)

def level1
  level2
end

def level2
  level3
end

def level3
  all = []
  ret = Thread.each_caller_location { |loc| all << [loc.class, loc.base_label, loc.lineno] }
  p [:all, ret, all]
  p [:eq_caller_locations, all.map { |_, b, l| [b, l] } == caller_locations(1).map { |x| [x.base_label, x.lineno] }]

  # Lazy early break returns the break value without walking further frames
  seen = []
  hit = Thread.each_caller_location do |loc|
    seen << loc.base_label
    break loc.base_label if loc.base_label == "level1"
  end
  p [:break_val, hit, seen]
  p [:break_nil, Thread.each_caller_location { break }]
  p [:next_val, Thread.each_caller_location { next :ignored }]

  # Optional start, length, and Range arguments
  p [:start0, (a = []; Thread.each_caller_location(0) { |l| a << l.base_label }; a)]
  p [:start2, (a = []; Thread.each_caller_location(2) { |l| a << l.base_label }; a)]
  p [:start1_len1, (a = []; Thread.each_caller_location(1, 1) { |l| a << l.base_label }; a)]
  p [:start1_len0, (a = []; Thread.each_caller_location(1, 0) { |l| a << l.base_label }; a)]
  p [:start1_len_nil, (a = []; Thread.each_caller_location(1, nil) { |l| a << l.base_label }; a)]
  p [:past_end, (a = []; r = Thread.each_caller_location(99) { |l| a << l.base_label }; [r, a])]
  p [:range_incl, (a = []; Thread.each_caller_location(1..2) { |l| a << l.base_label }; a)]
  p [:range_excl, (a = []; Thread.each_caller_location(0...2) { |l| a << l.base_label }; a)]
  p [:range_endless, (a = []; Thread.each_caller_location(1..) { |l| a << l.base_label }; a)]
  p [:range_beginless, (a = []; Thread.each_caller_location(..1) { |l| a << l.base_label }; a)]
  p [:range_neg, (a = []; Thread.each_caller_location(0..-2) { |l| a << l.base_label }; a)]
  p [:range_neg_beg, (a = []; Thread.each_caller_location(-1..-1) { |l| a << l.base_label }; a)]
  p [:range_empty, (a = []; Thread.each_caller_location(10..20) { |l| a << l.base_label }; a)]
  p [:range_far_neg, (a = []; Thread.each_caller_location(-99..-1) { |l| a << l.base_label }; a)]

  # Dynamic send
  p [:send0, (a = []; Thread.send(:each_caller_location, 0) { |l| a << l.base_label }; a)]
  p [:send1, (a = []; Thread.send(:each_caller_location) { |l| a << l.base_label }; a)]

  # Error cases
  p [:no_block, (begin; Thread.each_caller_location; rescue => e; [e.class, e.message]; end)]
  p [:no_block_past, Thread.each_caller_location(99)]
  p [:neg_start, (begin; Thread.each_caller_location(-1) {}; rescue => e; [e.class, e.message]; end)]
  p [:neg_len, (begin; Thread.each_caller_location(1, -1) {}; rescue => e; [e.class, e.message]; end)]
  p [:bad_type, (begin; Thread.each_caller_location("x") {}; rescue => e; [e.class, e.message]; end)]
  p [:too_many, (begin; Thread.each_caller_location(1, 2, 3) {}; rescue => e; [e.class, e.message]; end)]
end

level1

# Top-level yields no frames with default start=1
top = []
p [:top_default, Thread.each_caller_location { |l| top << l.base_label }, top]
p [:top_no_block, Thread.each_caller_location]

# Return from inside the block returns from the enclosing method
def early_return
  Thread.each_caller_location { return :returned }
  :unreachable
end
p [:early_return, early_return]

# Deep recursion inside the block may reallocate the frame stack while iterating
def recurse(n)
  n > 0 ? recurse(n - 1) : :ok
end

def stack_growth
  seen = []
  Thread.each_caller_location do |loc|
    recurse(64)
    seen << loc.base_label
  end
  seen
end
p [:stack_growth, stack_growth]

# Exception raised in block includes Thread.each_caller_location in backtrace
def raise_inside
  Thread.each_caller_location { raise "boom" }
rescue => e
  e.backtrace.first(3).map { |line| line.sub(/^.*:/, "") }
end
p [:raise_bt, raise_inside]

# Inside a spawned Thread
t = Thread.new do
  def in_thread
    a = []
    Thread.each_caller_location { |l| a << l.base_label }
    a
  end
  in_thread
end
p [:in_thread, t.value]

# Float-bounded ranges truncate ends toward zero via to_int
def fr_inner
  [1...2.5, 0..-2.5, 1.5..2.5, 1.5.., ..2.5].map do |rng|
    out = []
    Thread.each_caller_location(rng) { |l| out << l.base_label }
    [rng.to_s, out]
  end
end
def fr_mid; fr_inner; end
def fr_outer; fr_mid; end
p [:float_ranges, fr_outer]
