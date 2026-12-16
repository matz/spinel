# The raise replacing super still evaluates & and performs its conversion.
class Converter
  def to_proc
    puts "convert"
    -> { puts "unexpected yield" }
  end
end

class Invalid
  def to_proc = 42
end

class Object
  def method_missing(name, *args)
    if name == :first
      super(name, (puts "arg"; 4), &(puts "block"; name = :changed; nil))
    elsif name == :second
      super(name, &Converter.new)
    else
      super(name, &Invalid.new)
    end
  end
end

begin
  Object.new.first
rescue NoMethodError => e
  p e.name, e.args
end
begin
  Object.new.second
rescue NoMethodError => e
  p e.name
end
begin
  Object.new.third
rescue TypeError => e
  p e.class
end
