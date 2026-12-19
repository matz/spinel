v = loop do
  result = [1,2].select do |item|
    begin
      next true
    ensure
      next false if item == 1
    end
  end
  p result
  break 3
end
p v
