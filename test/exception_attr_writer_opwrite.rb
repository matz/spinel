# Operator writes where an exception class has the attribute writer: the ones no class
# answers raise as before, whatever the operand or the use of the value.
Held = Struct.new(:code)
class Full < StandardError
  attr_accessor :code
end
class Plain
  attr_accessor :code, :mark
end
def boom = raise(ArgumentError, "boom")

list = [Held.new(2), 1]
at = -1
begin
  list[at += 1].code += boom
rescue ArgumentError => e
  puts e.message
end
p at
p list[0].code

# a class with the writer alone
class Bare < StandardError
  attr_writer :mark
end
other = Plain.new
other.mark = 5
p other.mark
[IOError, Bare].each do |k|
  begin
    raise k
  rescue Bare, IOError => e
    begin
      r = (e.mark += 1)
      r = (e.mark &&= 6)
      p r
    rescue NoMethodError => n
      puts n.message
    end
    n = 1
    begin
      n = (e.mark += 1)
    rescue NoMethodError
      p n
    end
  end
end

# a private or a protected reader is not read
class Shut < StandardError
  attr_accessor :size
  private :size
end
class Near < StandardError
  attr_accessor :size
  protected :size
end
def refused
  yield
  puts "stored"
rescue NoMethodError => e
  puts e.class
end
[Shut, Near].each do |k|
  begin
    raise k
  rescue Shut, Near => e
    held = {a: e, b: 1}
    e.instance_variable_set(:@size, 3)
    refused { e.size += 1 }
    refused { e.size &&= 1 }
    refused { held[:a].size -= 1 }
    refused { $!.size += 1 }
    p e.instance_variable_get(:@size)
  end
end
