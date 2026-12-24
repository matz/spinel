class C
  attr_reader :x
end
class C
  attr_reader :x if ARGV.empty?
end
m = C.new.method(:x)
p m.source_location
p m.owner
