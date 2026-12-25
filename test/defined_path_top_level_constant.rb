# defined? of a path through a builtin that does not hold the constant, of a
# name the program writes at the top level: nil, as the read raises NameError.
X = 1
SEPARATOR = :own
K2 = Struct.new(:a)
class File; end
class Hash
  Y = 5
end
Math::Z = 6
Z = 7
Y = 8
class Integer
  class Inner; end
end
module Mixed
  W = 9
end
W = 10
class Range
  include Mixed
end
p defined?(File::X), defined?(String::X), defined?(Comparable::X), defined?(Process::X), defined?(StandardError::X)
p defined?(::File::X), defined?(File::K2), defined?(File::X::Z), defined?(File::X.foo)
p defined?(Object::X), defined?(::X), defined?(X)
p defined?(File::SEPARATOR), defined?(Float::MAX), defined?(File::Stat), defined?(Errno::ENOENT)
p defined?(Hash::Y), defined?(Math::Z), defined?(Integer::Inner), defined?(Array::Y), defined?(File::Z), defined?(Range::W)
p (defined?(File::X) ? File::X : :none)
puts "no File::X" unless defined?(File::X)
puts "both" if defined?(File::SEPARATOR) && !defined?(String::X)
class File
  p defined?(X), defined?(File::X)
end
begin
  File::X
rescue NameError => e
  puts e.message
end
