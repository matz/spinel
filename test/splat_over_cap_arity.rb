# More arguments than a splat is spread into (eight), given to a builtin beside a method of the
# program's of the name that takes a rest: CRuby's ArgumentError for the builtin's counts
class Own
  def include?(*a) = [:include?, a.size]
  def fetch(*a) = [:fetch, a.size]
  def count(*a) = [:count, a.size]
  def index(*a) = [:index, a.size]
  def key?(*a) = [:key?, a.size]
  def join(*a) = [:join, a.size]
  def [](*a) = [:[], a.size]
  def delete(*a) = [:delete, a.size]
end
def ary = [1]
def hash = { 1 => 2 }
def str = "ab"
def many(n = 9) = (1..n).to_a
def try
  yield
rescue ArgumentError => e
  puts e.message
end
def local(a) = ary.include?(*a)
try { local(many) }
try { ary.include?(*many) }
try { ary.fetch(*many(10)) }
try { ary.count(*many) }
try { ary.index(*many) }
try { ary.join(*many) }
try { ary[*many] }
try { ary.delete(*many) }
try { hash.include?(*many) }
try { hash.fetch(*many) }
try { hash.key?(*many) }
try { hash.count(*many) }
try { hash.delete(*many(12)) }
try { str.include?(*many) }
try { str.index(*many) }
try { (1..3).include?(*many) }
# fixed arguments count too, and a block may move the counts
try { ary.fetch(0, *many) }
try { ary.fetch(0, 0, 0, 0, 0, 0, 0, *many) }
try { ary.count(*many) { true } }
o = Own.new
p o.include?(*many), o.fetch(0, *many), o.count(*many(20)), o[*many], o.delete(*many)
