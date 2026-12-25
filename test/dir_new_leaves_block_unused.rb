# Dir.new takes no block: one given is left unused, and the call answers the Dir. Dir.open's block runs.
seven = proc { |d| 7 }
p Dir.new("/", &seven).class

def made(&blk) = Dir.new("/", &blk)
p made { |d| puts "not run" }.class
p made.class

p Dir.open("/", &seven)
p Dir.open("/") { |d| d.class }
