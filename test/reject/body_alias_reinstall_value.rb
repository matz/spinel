# spinel: reject-unsupported: where the call's value is read
# The internal cell write must never become the value of alias_method.
class Sample
  def original = 1
  def self.snapshot
    alias_method :copied, :original
  end
end

Sample.snapshot
p Sample.new.copied
class Sample
  def original = 2
end
p Sample.snapshot, Sample.new.copied
