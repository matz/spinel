# spinel: reject-unsupported: target resolves to a single fixed method
# The same installer sees two different definitions. A fixed copy would be wrong.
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
Sample.snapshot
p Sample.new.copied
