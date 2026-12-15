class Bag; include Enumerable; def each = (yield 1; yield 2); end
def mp(a, pr) = a.map(&pr)
def sl(a, pr) = a.select(&pr)
def ea(a, pr) = a.each(&pr)
def rj(a, pr) = a.reject(&pr)
def sb(a, pr) = a.sort_by(&pr)
def fm(a, pr) = a.flat_map(&pr)
def wi(a, pr) = a.each_with_index(&pr)
pr = nil
x = [[3, 1, 2], (1..3), {a: 1}, Bag.new, 1][ARGV.size]
[:mp, :sl, :ea, :rj, :sb, :fm, :wi].each do |m|
  r = send(m, x, pr)
  p [m, r.class, r.to_a]
end

nothing = nil
p [3, 1, 2].map(&nothing).class, (1..3).select(&nothing).to_a
p mp(x, nothing).size, sl(x, nothing).with_index.to_a
