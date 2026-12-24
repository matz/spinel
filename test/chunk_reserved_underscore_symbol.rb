begin
  p [1,2,3].chunk { |x| :_foo }.to_a
rescue => e
  p e.class, e.message
end
