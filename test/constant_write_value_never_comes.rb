# A constant whose only write takes a value that never comes stays undefined,
# and the write raises where it stands.
def err
  yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

begin
  TOP = TOP + 1
rescue NameError => e
  puts e.message
end
p defined?(TOP)

module Own; end
err { Own::SUM = Own::SUM + 1 }
err { Own::LIST = Own::LIST.map { |x| x } }
err { Own::NONE = raise("no value") }
err { Own::SAID = (puts "said"; raise ArgumentError, "after") }
p Own.constants, Own.const_defined?(:SUM), defined?(Own::NONE)
err { Own::NONE }

class Kind; end
k = Kind
begin
  k::COUNT += 1
rescue NameError => e
  puts e.message
end
begin
  k::FLAG = k::FLAG.size + 1
rescue NameError => e
  puts e.message
end
p Kind.constants

# one that another write sets is a constant as before
k::N ||= 5
k::N += 1
p Kind::N, defined?(Kind::N)
Own::SET = 1
p Own.constants
