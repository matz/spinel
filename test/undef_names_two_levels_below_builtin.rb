# Two names undefined at once in a class two levels below a builtin class: the builtin's methods are there to undefine.
class Row < Array; end
class Bare < Row
  undef_method :size, :first
end
begin
  Bare.new([1]).size
rescue NoMethodError => e
  p e.name
end
p Bare.new([1]).last

class Deep < Hash; end
class Deeper < Deep; end
class Shut < Deeper
  undef keys, values
end
begin
  Shut.new.values
rescue NoMethodError => e
  p e.name
end

class Fault < StandardError; end
class Mute < Fault
  undef_method :full_message, :backtrace
end
p Mute.new("m").message

# A name none of them has is still an error, after the ones ahead of it.
begin
  class Row
    undef_method :sum, :no_such
  end
rescue NameError => e
  puts e.message
end
class Again < Row; end
begin
  class Again
    undef_method :min, :nor_this
  end
rescue NameError => e
  puts e.message
end
