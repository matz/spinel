# A class keeps its class methods where it is one of several values a return,
# a next or a break hands over, whose Array a method such as fetch reads, and
# where a find's if-none argument answers it. Each route has a class, a method
# name and a runner of its own: one shared by them all would keep a method
# that a route loses.
# The Spread, Nexted and Broken cases never lost theirs: they are guards.

class Parser; def self.by_fetch = :fetch; end
class Loader
  def lookup(n)
    return :none, nil if n == 0
    return :ok, Parser
  end
end
class RunFetch; def go(r) = r.is_a?(Integer) ? r : r.by_fetch; end
p RunFetch.new.go(Loader.new.lookup(1).fetch(1)), RunFetch.new.go(3)

class Found; def self.by_find = :found; end
def found = return 1, Found
class RunFound; def go(r) = r.is_a?(Integer) ? r : r.by_find; end
p RunFound.new.go(found.find { |x| x != 1 }), RunFound.new.go(3)

class Largest; def self.by_max = :max; end
class Pair
  def self.make = return 1, Largest
end
class RunMax; def go(r) = r.is_a?(Integer) ? r : r.by_max; end
p RunMax.new.go(Pair.make.max_by { |x| x == 1 ? 0 : 1 }), RunMax.new.go(3)

class Spread; def self.by_spread = :spread; end
def spread
  list = [2, Spread]
  return 1, *list
end
class RunSpread; def go(r) = r.is_a?(Integer) ? r : r.by_spread; end
p RunSpread.new.go(spread.fetch(2)), RunSpread.new.go(3)

class Nexted; def self.by_next = :next; end
def yields = yield
class RunNext; def go(r) = r.is_a?(Integer) ? r : r.by_next; end
p RunNext.new.go(yields { next 1, Nexted }.fetch(1)), RunNext.new.go(3)

class Broken; def self.by_break = :break; end
def broken
  while true
    break 1, Broken
  end
end
class RunBreak; def go(r) = r.is_a?(Integer) ? r : r.by_break; end
p RunBreak.new.go(broken.fetch(1)), RunBreak.new.go(3)

class Absent; def self.by_if_none = :if_none; end
class RunIfNone; def go(r) = r.is_a?(Integer) ? r : r.by_if_none; end
p RunIfNone.new.go([1].find(-> { Absent }) { false }), RunIfNone.new.go(3)

class AbsentKey; def self.by_hash = :hash; end
class RunHash; def go(r) = r.is_a?(Integer) ? r : r.by_hash; end
none = -> { AbsentKey }
p RunHash.new.go({ a: 1 }.detect(none) { |_, v| v == 2 }), RunHash.new.go(3)
