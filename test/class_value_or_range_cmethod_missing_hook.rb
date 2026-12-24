# A class's own method_missing answers a call on a value that may also be
# a Range, where the Range never reaches the call.
class Hooked
  def self.method_missing(name, *args) = [:hooked, name, args]
end

[Hooked].each do |k|
  k = 1..3 if ARGV.size > 99
  begin
    p k.zork(1)
  rescue NoMethodError => e
    p e.class
  end
end

k2 = Hooked
k2 = 1..3 if ARGV.size > 99
p k2.zork(2)

# A Range that reaches the call misses the name.
[Hooked, 1..2].each do |k|
  begin
    p k.zork(3)
  rescue NoMethodError => e
    p e.message
  end
end
