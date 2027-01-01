class Pair
  def values = [1, 2]
  alias to_ary values
end
x = Pair.new
p [0].concat(x, [3])
class Pair
  def to_ary = [4, 5] if ARGV.empty?
end
a = [0, 3]
a[1, 0] = x
p a
p [0].concat(x, [3])
p x.values

class Other
  def values = [6]
  alias_method :to_ary, :values
  def to_ary = [7] unless ARGV.empty?
end
p [0].concat(Other.new, [3])

class K
  def source = :source
  alias pick source
  private :pick
  alias saved pick
  def pick = :later unless ARGV.empty?
end
p K.private_method_defined?(:saved)

class A
  def initialize = 1
  alias reset initialize
  case ARGV.size
  when 5
    def reset = 42
  end
end
p A.private_method_defined?(:reset)

class Array
  begin
    def source = 1
    alias first source
    def first = 2 if ARGV.empty?
  ensure
    nil
  end
end
p [3].first

class Reopened
  def source = 1
  alias from_reopening source
end
result = [(class Reopened
  if ARGV.empty?
    def from_reopening = 2
    :taken
  else
    :skipped
  end
end)]
p result

class Exhaustive
  def source = 1
  alias from_chain source
  if ARGV.empty?
    def from_chain = 2
  else
    def from_chain = 3
  end
end
p Exhaustive.instance_methods(false).sort

class Listed
  def source = 1
  alias visible source
  if ARGV.empty?
    def visible = 2
  end
end
p Listed.instance_methods(false).sort

# A keyword alias answers nil. alias_method answers the new name.
class Snapshot
  keyword = begin
    def source = 10
    alias chosen source
  end
  via_call = begin
    def other = 11
    alias_method :copied, :other
  end
  p [keyword, via_call]
  def chosen = 20 if ARGV.empty?
  def copied = 21 unless ARGV.empty?
end
p Snapshot.new.chosen, Snapshot.new.copied
