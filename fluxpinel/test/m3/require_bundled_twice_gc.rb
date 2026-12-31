# require of a bundled library, again and again while the collector runs
200.times { |i| require "shellwords"; +"x" * (i % 7) }
p require("shellwords"), Shellwords.split("a 'b c'")
