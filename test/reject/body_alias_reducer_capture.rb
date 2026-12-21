# spinel: reject-unsupported: target resolves to a single fixed method
# The reducer calls method(:copied) and can observe the copy's identity.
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
Sample.snapshot
p [Sample.new, :copied].reduce(:method).original_name
