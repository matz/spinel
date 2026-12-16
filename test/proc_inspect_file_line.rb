# Proc#inspect prints the file and line of the block or lambda the Proc was
# made from, and a Symbol's to_proc its name, as CRuby does.
# The directory part of the path is cut, so the answer is the same wherever
# the program is run from.
pr = proc { |x| x }
puts pr.inspect.sub(/0x\h+/, "XX").sub(/\S*\/(?=proc_inspect)/, "")
l = ->(a, b) { a }
puts l.inspect.sub(/0x\h+/, "XX").sub(/\S*\/(?=proc_inspect)/, "")
def m(&b) = b
puts m { }.inspect.sub(/0x\h+/, "XX").sub(/\S*\/(?=proc_inspect)/, "")
puts proc { }.to_s.sub(/0x\h+/, "XX").sub(/\S*\/(?=proc_inspect)/, "")
p proc { }.source_location.then { |f, n| [File.basename(f), n] }
puts method(:puts).to_proc.inspect.sub(/0x\h+/, "XX").sub(/\S*\/(?=proc_inspect)/, "")
puts :upcase.to_proc.inspect.sub(/0x\h+/, "XX").sub(/\S*\/(?=proc_inspect)/, "")
def take(&b) = b
puts take(&:size).inspect.sub(/0x\h+/, "XX").sub(/\S*\/(?=proc_inspect)/, "")
p take(&:size).source_location, :x.to_proc.source_location
puts :"a b".to_proc.inspect.sub(/0x\h+/, "XX").sub(/\S*\/(?=proc_inspect)/, "")
pr2 = proc do |a|
  a
end
puts pr2.inspect.sub(/0x\h+/, "XX").sub(/\S*\/(?=proc_inspect)/, ""), "#{pr2}".sub(/0x\h+/, "XX").sub(/\S*\/(?=proc_inspect)/, "")
x = [proc { 1 }, 2].first
puts x.inspect.sub(/0x\h+/, "XX").sub(/\S*\/(?=proc_inspect)/, "")
puts pr2.curry.inspect.sub(/0x\h+/, "XX").sub(/\S*\/(?=proc_inspect)/, "")
p pr2.source_location.then { |f, n| [File.basename(f), n] }
