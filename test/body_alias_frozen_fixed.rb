class Sample
  def original = 1

  def self.snapshot
    alias_method :copied, :original
  end
end

class Sample
  def original = 2
end
holder = [Sample].first
holder.freeze
begin
  Sample.snapshot
rescue FrozenError => e
  p e.message, e.receiver == Sample
end
p Sample.new.respond_to?(:copied)

# A singleton class can be frozen independently of the attached class.
class Counter
  class << self
    def read(n) = n + 1
    def save
      alias saved read
    end
  end
end
Counter.save
class Counter
  def self.read(n) = n + 10
end
p Counter.saved(4)
Counter.singleton_class.freeze
p Counter.frozen?, Counter.singleton_class.frozen?
begin
  Counter.save
rescue FrozenError => e
  p e.message, e.receiver == Counter.singleton_class
end
p Counter.saved(4)

# Even when the alias is never read, the final alias_method must check freezing.
class UnusedAlias
  def value = 1
  def self.install
    alias_method :unused, :value
  end
end
UnusedAlias.install
class UnusedAlias
  def value = 2
end
UnusedAlias.freeze
begin
  UnusedAlias.install
  p :missed
rescue FrozenError => e
  p e.class, e.receiver == UnusedAlias
end
