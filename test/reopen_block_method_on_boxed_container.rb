# A method that takes a block, which the program defines on Array or Hash
# (by reopening it or by prepending a module), runs on a receiver that may
# hold another type, as it does on an unboxed one.
class Array
  def map = :mine
  def select(&b) = [:sel, b.call(5)]
  def reject
    r = []
    each { |x| r << x unless yield(x) }
    [:rej, r]
  end
end
h = [1, 2]
h = {3 => 4} if ARGV.size > 99
p h.map { |v| v }
p h.select { |v| v * 2 }
p h.reject { |v| v > 1 }
p [1].map { |v| v }
g = {3 => 4}
g = [1] if ARGV.size > 99
p g.map { |k, v| k + v }
p g.select { |k, v| v > 1 }
p h.count { |v| v > 1 }

class Hash
  def each_pair = [:hash]
end
e = {1 => 2}
e = [] if ARGV.size > 99
p e.each_pair { |k, v| v }

module HS
  def filter_map = [:hash, super]
end
class Hash
  prepend HS
end
f = {1 => 2}
f = [] if ARGV.size > 99
p f.filter_map { |k, v| v if v > 1 }
f2 = ARGV.size > 99 ? 1 : {1 => 2}
p f2.filter_map { |k, v| v if v > 1 }
