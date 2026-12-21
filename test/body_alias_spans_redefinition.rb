# The alias keeps each body until the installer runs again.
class Sample
  def original = 1

  def self.snapshot
    alias_method :copied, :original
  end
end

s = Sample.new
p s.respond_to?(:copied)
Sample.snapshot
p s.copied
class Sample
  def original = 2
end
p s.copied, s.original
Sample.snapshot
p s.copied
class Sample
  def original = 3
end
p s.copied
Sample.snapshot
p s.send(:copied)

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
Counter.save
p Counter.saved(4)
