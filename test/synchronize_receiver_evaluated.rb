# A synchronize call evaluates its receiver before the block: a value
# without synchronize raises NoMethodError and the block does not run.
def mk = (puts "mk"; Monitor.new)
p mk.synchronize { 3 }
begin
  Object.new.synchronize { puts "no" }
rescue NoMethodError => e
  p e.name
end
begin
  5.synchronize { puts "no" }
rescue NoMethodError => e
  p e.name
end
x = [1]
begin
  x.synchronize { puts "no" }
rescue NoMethodError => e
  p e.message
end
begin
  nil.synchronize { puts "no" }
rescue NoMethodError => e
  p e.message
end
