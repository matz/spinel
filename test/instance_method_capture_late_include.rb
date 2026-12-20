# A later include cannot fill an earlier gap in lookup.
class Other
  def map = :other
end
class Child
  def map = :own
  remove_method :map
end
klass = ARGV.empty? ? Child : Other
begin
  klass.instance_method(:map)
rescue NameError => e
  p e.name, e.receiver
end
class Child
  include Enumerable
end
