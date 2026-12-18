Entry = Data.define(:value)
class << Entry
  alias saved []
end

# Keyword setup requires a typed result slot only on the constructor path.
def build(k)
  p k.saved(value: p(1))
rescue NoMethodError => e
  p [e.name, e.message.include?("private")]
end

build(Entry)
class << Entry
  private :saved
end
build(Entry)
class << Entry
  public :saved
end
build(Entry)
