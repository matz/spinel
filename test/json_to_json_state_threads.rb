# Two Threads walk at once, one in JSON.generate and one in JSON.dump: each
# #to_json gets the State of its own walk, at its own depth.
require "json"

class D
  def to_json(*a)
    s = a[0]
    x = 0
    200.times { x += 1 }
    "[#{s.depth},#{s.max_nesting}]"
  end
end

bad = Queue.new
th = [
  Thread.new { 1000.times { r = JSON.generate([[[D.new]]]); bad << r unless r == "[[[[3,100]]]]" } },
  Thread.new { 1000.times { r = JSON.dump([D.new]); bad << r unless r == "[[1,0]]" } },
]
# (a worker still running after the wait is a failure, not a pass)
p th.map { |t| !t.join(60).nil? }
p bad.size
