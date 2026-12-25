a = [1, 2, 3]
k = ["1", 0][0]
begin
  a[k] = 9
  p a
rescue => e
  p e.class
end
begin
  p a[k]
rescue => e
  p e.class
end
