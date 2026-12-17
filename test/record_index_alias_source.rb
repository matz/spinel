# The record's own [] precedes an included module's implementation.
module Index
  def [](*) = :custom
end
Entry = Data.define(:x)
class << Entry
  include Index
  alias saved []
end
def via(k) = k.saved(1)
p via(Entry)

Point = Struct.new(:x)
begin
  class << Point
    undef_method :[]
    alias saved []
  end
  p :unexpected
rescue NameError => e
  p [e.class, e.name]
end
