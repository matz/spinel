# A to_hash only method_missing answers does not hide a TypeError, nor a
# to_hash written elsewhere.
class MM
  def method_missing(n, *a) = n == :to_hash ? {mm: 1} : super
  def respond_to_missing?(n, p = false) = n == :to_hash || super
end
def t
  p yield
rescue TypeError => e
  puts e.message
end
x = ARGV.size > 5 ? MM.new : nil
t { {a: 1}.merge(x) }
t { {a: 1}.merge(MM.new) }
t { Hash(MM.new) }

class Two
  def to_hash = {two: 1}
end
class Two
  def method_missing(n, *a) = n == :to_hash ? {mm: 2} : super
  def respond_to_missing?(n, p = false) = n == :to_hash || super
end
t { {a: 1}.merge(Two.new) }

# A subclass that answers for itself keeps its parent as written.
class Base
  def method_missing(n, *a) = n == :to_hash ? {base: 1} : super
  def respond_to_missing?(n, p = false) = n == :to_hash || super
end
class Deny < Base
  def respond_to_missing?(n, p = false) = false
end
t { {a: 1}.merge(Deny.new) }
t { Deny.new.respond_to?(:to_hash) }

# The def written for a class stays public under a private section.
class Priv
  private
  def method_missing(n, *a) = n == :to_hash ? {priv: 1} : super
  def respond_to_missing?(n, p = false) = n == :to_hash || super
end
def kw(**k) = k
t { kw(**Priv.new) }
t { {a: 1}.merge(Priv.new) }
