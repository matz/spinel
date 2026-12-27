# A require "psych" that raises runs again at the next one.
require "tmpdir"

Dir.mktmpdir do |d|
  File.write("#{d}/date.rb", "raise 'broken date'\n")
  $LOAD_PATH.unshift(d)
  2.times do
    require "psych"
  rescue RuntimeError => e
    puts e.message
  end
  $LOAD_PATH.shift
end
p require("psych"), require("psych")
puts Psych.dump(1..2)
