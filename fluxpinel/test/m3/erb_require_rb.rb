# require "erb.rb" gives the methods of ERB that need eval too.
p require("erb.rb"), require("erb")
puts ERB.new("<%= 1 + 1 %>").result
