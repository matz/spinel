# frozen_string_literal: true
# Regression test for tramp_emit refactoring: Method#to_proc and dynamic send
# with String Range / value-object String defaults across GC allocations,
# rest/kwrest/post/optional parameters, and block forwarding.

class Tag
  attr_reader :label
  def initialize(label)
    @label = label
  end
end

def churn
  GC.start
  arr = []
  200.times { |i| arr << "tmp_#{i}" }
  arr.size
end

class Worker
  def initialize(prefix)
    @prefix = prefix
  end

  def with_srange(r = ("a" + "a")..("z" + "z"), n = churn)
    "#{@prefix}:#{r.begin}..#{r.end}:#{n}"
  end

  def with_tag(t = Tag.new("lbl_" + "ok"), n = churn)
    "#{@prefix}:#{t.label}:#{n}"
  end

  def complex(a, b = 10, *rest, tail, k:, opt: 20, **kw, &blk)
    bval = blk ? blk.call(a) : -1
    [a, b, rest, tail, k, opt, kw, bval]
  end

  def self.make_tag(s = "cls")
    "#{name}:#{s}"
  end
end

class SubWorker < Worker
end

w = Worker.new("W")
p1 = w.method(:with_srange).to_proc
puts p1.call
p2 = w.method(:with_tag).to_proc
puts p2.call
p3 = w.method(:complex).to_proc
p p3.call(1, 2, 3, 4, k: 5, extra: 6) { |x| x * 10 }
p p3.call(1, 99, k: 7)

# Dynamic send exercises _dt_ direct-send trampolines
puts w.public_send(:with_srange)
puts w.public_send(:with_tag)
p w.public_send(:complex, 1, 2, 3, k: 8, z: 9) { |x| x + 100 }
puts SubWorker.method(:make_tag).to_proc.call
puts SubWorker.method(:make_tag).to_proc.call("custom")
