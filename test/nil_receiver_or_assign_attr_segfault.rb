def lookup(n) = n == 1 ? Struct.new(:work).new(true) : nil
acc = lookup(2)
begin
  acc.work ||= 1
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end
puts "after"
