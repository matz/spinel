Row = Struct.new(:value)
class << Row
  private :[]
  alias saved []
end

def read
  p Row.saved(1)
rescue NoMethodError => e
  p e.name
end

read
class Row
  def self.public_class_method(*args) = :custom
  result = begin
    send(:public_class_method, :saved)
  end
  p result
end
read

Entry = Data.define(:value)
class << Entry
  alias saved []
end
class Entry
  skipped = false && begin
    send(:private_class_method, "saved")
  end
  p skipped
end
p Entry.saved(2)
