# A program's own Proc#call is for the calls the program writes: a Proc given
# as a block, to a builtin or to a method that yields, runs its own body.
class Proc
  def call(*a) = [:own, a]
end

def once = yield(5)
def pass(&b) = [5].map(&b)
def each_one(&b) = [1, 2].each { |v| yield v }

known = proc { |a| p [:blk, a]; a.is_a?(Integer) && a > 1 }
boxed = [known, 3][0]
strict = [lambda { |a| p [:lam, a]; a }, 3][0]

p [1, 2, 3].select(&boxed), [1, 2, 3].count(&boxed), [1, 2, 3].any?(&boxed)
p (1..3).map(&boxed), [1, 2, 3].find(&boxed), [1, 2].flat_map(&boxed)
p [2, 1].sort_by(&strict), { a: 1 }.map(&boxed)
p [1, 2, 3].select(&known), (1..2).map(&known), 2.times(&known)
p once(&boxed), once(&known), once(&strict)
p pass(&boxed), pass(&known)
each_one(&boxed)
each_one(&known)

p boxed.call(1), boxed.(1, 2), known.call(1), known.(), strict.call(4)
