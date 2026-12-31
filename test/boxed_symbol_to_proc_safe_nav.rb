a = [:upcase, "k"]
p a[0]&.to_proc.call("m")
p a[5]&.to_proc
x = a[0]
p x&.to_proc.call("m")
x = a[2]
p x&.to_proc
begin
  p a[1]&.to_proc
rescue NoMethodError => e
  p e.name
end
