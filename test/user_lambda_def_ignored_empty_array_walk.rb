def lambda(&b) = "str"
xs = []
begin
  p xs.map(&lambda { |x| x })
rescue => e
  p e.class
end
