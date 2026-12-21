# The alias copies the definition live when the installer runs.
class Record
  def original = 1

  def self.snapshot
    alias_method :copied, :original
  end

  def self.save_middle(_arg)
    alias middle original
  end
end

r = Record.new
p r.respond_to?(:copied)
Record.snapshot
# The argument runs before the copy, even in the same statement.
Record.save_middle(class Record
  def original = 2
end)
class Record
  def original = 3
end
p r.copied, r.middle, r.original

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
p Counter.saved(4), Counter.read(4)
