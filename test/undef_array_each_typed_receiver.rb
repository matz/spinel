class Array; undef_method :each; end
begin
  [1].each { |x| p x }
rescue NoMethodError => e
  puts "NoMethodError"
end
