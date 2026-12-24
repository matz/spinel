begin
  p [3, 1].sort!(&:nil_nope)
rescue NoMethodError => e
  puts "NoMethodError"
end
