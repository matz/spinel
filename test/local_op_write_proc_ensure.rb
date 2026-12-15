n = 1
pr = proc do
  n *= begin
    break 7 if n == 1
    2
  ensure
    puts "ensure"
  end
end
begin
  pr.call
rescue LocalJumpError
  puts "caught"
end

s = "ab"
pr = proc do
  s *= begin
    break 7 if s == "ab"
    2
  ensure
    puts "string ensure"
  end
end
begin
  pr.call
rescue LocalJumpError
  puts "string caught"
end
