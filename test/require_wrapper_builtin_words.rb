# A wrapper given the words of a long loop, a library CRuby has loaded at boot under both spellings, and a library whose
# name the wrapper completes
def load_it(name) = require(name)
def load_io(name) = require("io/#{name}")
p load_it("monitor.rb"), load_it("monitor")
%w[socket socket socket socket socket socket socket socket socket socket socket socket socket socket socket socket socket ostruct].each do |w|
  load_it(w)
end
p OpenStruct.new(a: 1).a, TCPServer.name
p load_io("console"), load_io("console")
