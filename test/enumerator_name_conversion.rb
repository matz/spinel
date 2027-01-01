class EnumName
  def to_str
    puts "convert"
    "each"
  end
end

def make_enum(name)
  e = [1, 2].each
  result = e.enum_for(name, (puts "arg"; 1))
  p result.class
rescue => err
  p err.class
end
make_enum(42)
make_enum(EnumName.new)
make_enum(:missing)
name = +"each"
items = [3, 4].to_enum(name)
name.replace("missing")
begin
  p items.to_a
rescue => err
  p err.class
end
