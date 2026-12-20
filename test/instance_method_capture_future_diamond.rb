# Shared paths behind a future include must not answer a placed lookup.
module L0
  include Enumerable
end
module R0
  include Enumerable
end
module L1
  include L0
  include R0
end
module R1
  include L0
  include R0
end
module L2
  include L1
  include R1
end
module R2
  include L1
  include R1
end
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
  include L2
end
