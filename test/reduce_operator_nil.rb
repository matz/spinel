a = [1, 2]
op = 1
begin
  a.slice(9..10).reduce(op)
rescue NoMethodError => e
  p e.name, e.receiver, e.args
end
begin
  a.slice(9..10).inject(10, op)
rescue NoMethodError => e
  p e.name, e.receiver, e.args
end
p a.slice(9..10)&.reduce(op)
p a.slice(0..1).reduce(:+)
