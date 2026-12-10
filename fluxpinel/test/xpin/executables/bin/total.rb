# A second program of the project: each bin/NAME.rb has an executable of
# its own. This one does not use lib/label.rb, so its executable does not
# have that file.
require_relative "../lib/count"

count = Count.new
ARGV.each { |word| count.add(word) }
p [File.basename($0), count.total, defined?(Label)]
