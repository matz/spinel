# Array.[] of the program's, defined after a call on a class value
k = [Array, 3].first
p k[1]
class Array
  def self.[](*a) = "late #{a}"
end
p k[2]
p Array[3]
