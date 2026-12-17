# A lifted block's or lambda's own block parameter, captured by a lambda
# it answers, lives in a cell of the proc body.
def it(&cb)
  first = cb.call { it { |q| q } if ARGV.size > 99; "first" }
  first.call
end
p it { |&ex| ex = ex; -> { ex.call } }
mk = ->(&b) { b = b; -> { b ? b.call(2) : :none } }
p mk.call { |x| x * 21 }.call
p mk.call.call
pr = proc { |a, &b| b = b; [a, -> { b&.call(a) }] }
r = pr.call(5) { |v| v + 1 }
p r[0], r[1].call
r2 = pr.call(6)
p r2[1].call
def run2(&cb)
  run2 { } if ARGV.size > 99
  cb.call(3) { |y| y * 2 }.call
end
p run2 { |n, &blk| blk = blk; -> { blk.call(n) } }
