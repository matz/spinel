# A write to a constant of a class that is opened further down.
v = 1
begin
  Later::SIZE = v
rescue NameError => e
  puts e.message
end
class Later; end
p v, defined?(SIZE), defined?(Later::SIZE)
Later::SIZE = v
p Later::SIZE
