# Array.[]
p Array[Integer], Array[1, 2], Array[], Array[*1..3], Array[nil], Array["a" => 1], Array[1, k: 2], Array.[](4), Array.method(:[]).call(5), Array.send(:[], 6), [1].map(&Array.method(:[]))
class S < Array; end; p S[1, 2].class, Array[1].frozen?, ::Array[7]

# a [] of the program in Array itself has none above it
class SubOfArray < Array; def self.[](*a) = super; end
p SubOfArray[1, 2].class
class Array; def self.[](*a) = super.reverse; end
begin
  Array[1, 2]
rescue NoMethodError => e
  p e.message
end
