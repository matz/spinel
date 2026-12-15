# Proc#inspect prints the file and line of the block or lambda the Proc was
# made from, and a Symbol's to_proc its name, as CRuby does.
pr = proc { |x| x }
puts pr.inspect.sub(/0x\h+/, "XX")
l = ->(a, b) { a }
puts l.inspect.sub(/0x\h+/, "XX")
def m(&b) = b
puts m { }.inspect.sub(/0x\h+/, "XX")
puts proc { }.to_s.sub(/0x\h+/, "XX")
p proc { }.source_location
puts method(:puts).to_proc.inspect.sub(/0x\h+/, "XX")
puts :upcase.to_proc.inspect.sub(/0x\h+/, "XX")
def take(&b) = b
puts take(&:size).inspect.sub(/0x\h+/, "XX")
p take(&:size).source_location, :x.to_proc.source_location
puts :"a b".to_proc.inspect.sub(/0x\h+/, "XX")
pr2 = proc do |a|
  a
end
puts pr2.inspect.sub(/0x\h+/, "XX"), "#{pr2}".sub(/0x\h+/, "XX")
x = [proc { 1 }, 2].first
puts x.inspect.sub(/0x\h+/, "XX")
puts pr2.curry.inspect.sub(/0x\h+/, "XX")
p pr2.source_location
