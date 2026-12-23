a = nil
begin
  p(a&.each_slice(2).map { |x| x })
rescue NoMethodError => e
  puts "NoMethodError: #{e.message[0, 27]}"
end
