module Other; class Token; def self.hi = :other_token; end; end
begin
  p String::Token.hi
rescue NameError => e
  puts "NameError"
end
begin
  p Comparable::Token.hi
rescue NameError => e
  puts "NameError"
end
