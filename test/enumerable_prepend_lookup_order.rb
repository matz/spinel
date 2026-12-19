# An explicit method wins at its own position. A wrapper that only
# includes Enumerable shares the copy behind the earlier undef.
module HiddenFold
  include Enumerable
  undef reduce, inject
end
module OwnFold
  include Enumerable
  def reduce(*args) = :own
end
module PlainFold
  include Enumerable
end
class Bag
  prepend HiddenFold
  prepend OwnFold
  def run = reduce(:+)
end
def inject = :top
class OtherBag
  prepend HiddenFold
  prepend PlainFold
  def run_empty = inject()
  def run = reduce(:+)
end
p Bag.new.reduce(:+), Bag.new.run
p (OtherBag.new.reduce(:+) rescue $!.class)

# The implicit call must raise on the actual receiver with its arguments.
other = OtherBag.new
begin
  other.run
rescue NoMethodError => e
  p e.class, e.name, e.args, e.receiver.equal?(other)
end

# The undef also hides the top-level method, even without arguments.
begin
  other.run_empty
rescue NoMethodError => e
  p e.name, e.args
end
