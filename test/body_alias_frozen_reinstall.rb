class Sample
  def original = 1

  def self.snapshot
    alias_method :copied, :original
  end
end

Sample.snapshot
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
p Sample.new.copied
