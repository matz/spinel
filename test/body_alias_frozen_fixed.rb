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
