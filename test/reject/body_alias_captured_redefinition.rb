# spinel: reject-unsupported: target resolves to a single fixed method
# A captured Method also needs the identity of the selected definition.
class Sample
  def original = 1
  def self.snapshot
    alias_method :copied, :original
  end
end
lookup = :method
Sample.snapshot
p Sample.new.send(lookup, :copied).original_name
class Sample
  def original = 2
end
Sample.snapshot
p Sample.new.send(lookup, :copied).original_name
