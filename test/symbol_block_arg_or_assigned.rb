# A Symbol passed as a block argument, held in a variable that `||=`, `&&=`
# or an optional parameter gives it.
s = nil
s ||= :to_s
p [1].map(&s)

t = :to_s
t &&= :succ
p [1].map(&t)

u = nil
p [1].map(&(u ||= :to_s))

w = :to_s if s
p [1].map(&w)

h = {}
v = h[:x] || :to_s
p [1].map(&v)
h[:by] ||= :pred
p [1].map(&h[:by])

a = []
a[0] ||= :to_s
p [1].map(&a[0])

$sym ||= :to_s
p [1].map(&$sym)

class Keeper
  @@shared = nil

  def initialize(by = nil)
    @by = by
    @by ||= :to_s
  end

  def go = [1].map(&@by)

  def shared
    @@shared ||= :succ
    [1].map(&@@shared)
  end
end
p Keeper.new.go, Keeper.new(:succ).go, Keeper.new.shared

# the default a Proc, the argument a Symbol
def each_by(by = nil)
  by ||= proc { |x| x + 1 }
  [1, 2].map(&by)
end
p each_by, each_by(:to_s), each_by(proc { |x| x * 3 })

def sorted(by = proc { |x| -x })
  [1, 2].sort_by(&by)
end
p sorted, sorted(:to_s)

def grouped(by: nil)
  by ||= :even?
  [1, 2].group_by(&by)
end
p grouped, grouped(by: :odd?)

def converted(by = nil)
  by ||= proc { |x| x + 1 }
  by.to_proc.call(1)
end
p converted, converted(:to_s)
