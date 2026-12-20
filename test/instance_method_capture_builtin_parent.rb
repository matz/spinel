class E < StandardError
end
class Other
  def keys = :other
end
k = ARGV.empty? ? E : Other
begin
  p k.instance_method(:keys).owner
rescue NameError => e
  p e.name, e.receiver
end
