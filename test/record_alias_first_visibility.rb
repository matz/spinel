Row = Struct.new(:value)
class << Row
  begin
    private :[], :missing
  rescue NameError
  end
  alias saved []
  public :[]
  alias_method :saved, :[]
end
begin
  p Row.saved(4)
rescue NoMethodError => e
  p [e.name, e.message.include?("private")]
end
p Row[5]

Entry = Data.define(:value)
class << Entry
  protected :[]
  alias_method :saved, :[]
  public :[]
  alias saved []
end
begin
  p Entry.saved(6)
rescue NoMethodError => e
  p [e.name, e.message.include?("protected")]
end
p Entry[7]

# The missing name stops private before it reaches [].
Item = Struct.new(:value)
class << Item
  begin
    private :missing, :[]
  rescue NameError
  end
  alias saved []
  public :[]
  alias saved []
end
p Item.saved(8)
