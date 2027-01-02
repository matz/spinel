# spinel: share
# A block, lambda, or assignment in the RHS of `==`, `!=`, or `===` on a
# nilable typed variable still runs `Object#==` for nil before and after the
# class defines its own `==`, preserving left-to-right single evaluation.

class StrSub < String; end
class ArySub < Array; end
class RowSub < Struct.new(:v); end
class ExcSub < StandardError; end

class Object
  def ==(o) = o.equal?(5)
end

def pick_str(f, log)
  log << :r
  f ? StrSub.new("a") : nil
end

def eq_str(x) = x == [5].map { |v| v }.first
def ne_str(x) = x != [5].map { |v| v }.first

xs = ARGV.empty? ? nil : StrSub.new("a")
p xs == [5].map { |v| v }.first
p xs == [5].find { |v| v.equal?(5) }
p xs != [5].map { |v| v }.first
p xs == (y1 = 5)
p xs == ->(z) { z }.call(5)
p xs === [5].map { |v| v }.first
p y1
p eq_str(xs), ne_str(xs), eq_str(StrSub.new("a"))

xr = ARGV.empty? ? nil : RowSub.new(1)
p xr == [5].map { |v| v }.first
p xr != [5].map { |v| v }.first
p xr === [5].map { |v| v }.first
p xr == ->(z) { z }.call(5)

xa = ARGV.empty? ? nil : ArySub.new([1])
xe = ARGV.empty? ? nil : ExcSub.new("m")
p xa == [5].map { |v| v }.first, xa != [5].map { |v| v }.first
p xe == [5].map { |v| v }.first, xe === [5].map { |v| v }.first

log = []
p pick_str(false, log) == ([5].map { |v| log << :a; v }.first)
p pick_str(true, log) == ([5].map { |v| log << :a; v }.first)
p log

class StrSub
  def ==(o) = false
end
class RowSub
  def ==(o) = false
end
class ArySub
  def ==(o) = false
end
class ExcSub
  def ==(o) = false
end

p xs == [5].map { |v| v }.first
p xs == ->(z) { z }.call(5)
p xr === [5].map { |v| v }.first
p xa == [5].map { |v| v }.first
p xe === [5].map { |v| v }.first
p eq_str(xs), ne_str(xs), eq_str(StrSub.new("a"))
p pick_str(false, log) == ([5].map { |v| log << :a; v }.first)
p pick_str(true, log) == ([5].map { |v| log << :a; v }.first)
p log
