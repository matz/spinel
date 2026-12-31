class Account; end

def number(value) = value.to_i
def convert(value, name) = value.__send__(name)

[Account, Comparable, "12", 3, nil].each do |value|
  begin
    p number(value)
  rescue NoMethodError => error
    puts error.message
  end
  begin
    p convert(value, :to_i)
  rescue NoMethodError => error
    puts error.message
  end
end
