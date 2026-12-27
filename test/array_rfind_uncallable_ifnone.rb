# An ifnone that cannot be called is CRuby's NoMethodError where rfind finds
# no element.
begin
  [1, 2, 3].rfind(42) { |x| false }
rescue NoMethodError
  puts "NoMethodError"
end
