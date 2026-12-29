# A walk with a splat beside its block argument, on a receiver of more than one
# type, answers what the walk answers: its receiver, a count, a new Array.
def l(x) = x
class Any
  def method_missing(n, *a, &b) = [n, a, b&.call(7)]
  def respond_to_missing?(*) = true
end
blk = [proc { |z| z }, 1][0]

[[3, 1], { a: 1 }, 1..2].each { |r| p r.each_with_index(*l([]), &blk) }
[[3, 1], { a: 1 }, 1..2, Any.new].each { |r| p r.each_with_index(*l([]), &blk) }
[[3, 1], 1..2].each do |r|
  p r.find(*l([]), &blk), r.count(*l([]), &blk), r.sum(*l([]), &blk)
  p r.map(*l([]), &blk), r.min_by(*l([]), &blk)
end
