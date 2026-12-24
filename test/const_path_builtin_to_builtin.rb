begin
  p Array::String
rescue NameError => e
  puts "NameError #{e.message}"
end
x = Array::Integer rescue "rescued"
p x
