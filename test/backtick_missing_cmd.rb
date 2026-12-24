begin
  p `missing_q1`
rescue SystemCallError => e
  puts "#{e.class}"
end
