# A block argument that runs code runs ahead of the NoMethodError of a call no
# method answers, with the receiver and arguments on the exception.
def callback
  puts "block argument"
  -> { puts "body" }
end
begin
  "payload".-(2, &callback)
rescue NoMethodError => e
  p e.class, e.name, e.receiver, e.args
end
value = String.new("payload")
begin
  value.-(2, &callback)
rescue NoMethodError => e
  p [e.receiver, e.args]
end
begin
  p value.nothing(3, &callback)
rescue NoMethodError => e
  p [e.name, e.receiver, e.args]
end
begin
  [1, 2].nothing(&callback)
rescue NoMethodError => e
  p [e.name, e.receiver, e.args]
end
begin
  value.nothing((puts "argument"; 4), &callback)
rescue NoMethodError => e
  p e.message
end
