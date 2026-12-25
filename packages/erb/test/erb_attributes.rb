# The attributes of an ERB: no filename until one is set, the template's
# encoding, and location= for the filename and the line at once.
require "erb"
erb = ERB.new("abc")
p erb.filename, erb.lineno, erb.encoding
erb.location = ["page.erb", 7]
p erb.filename, erb.lineno
erb.location = "other.erb"
p erb.filename, erb.lineno
erb.location = "third.erb", nil
p erb.filename, erb.lineno
erb.filename = "last.erb"
erb.lineno = 3
p erb.filename, erb.lineno
p ERB.new("abc".b).encoding
p ERB.version == ERB::VERSION
[nil, 5, ["a"]].each do |x|
  begin
    p ERB.new(x).filename
  rescue NoMethodError => e
    puts e.message
  end
end
