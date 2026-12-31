require "resolv"

class Addresses
  def initialize(name, answers)
    @name = name
    @answers = answers
  end

  def each_address(name)
    p [@name, name]
    @answers.each { |answer| yield answer } if @name == name
  end
end

first = Addresses.new("first", ["192.0.2.1", "192.0.2.2"])
second = Addresses.new("second", ["192.0.2.3"])
last = Addresses.new("first", ["192.0.2.4"])
resolver = Resolv.new([first, second, last])
p resolver.getaddresses("first"), resolver.getaddress("second")
p resolver.each_address("first") { |ip| puts ip }
p resolver.getaddresses("missing")
begin
  resolver.getaddress("missing")
rescue Resolv::ResolvError => e
  puts e.message
end
p resolver.getaddresses("::1")
p Resolv.new([]).getaddresses("missing")
p Resolv.new.getaddress("192.0.2.9")
hosts = Resolv::Hosts.new(File::NULL)
p Resolv.new([hosts, second]).getaddresses("second")
p Resolv.new.getaddresses("localhost").include?("127.0.0.1")
p resolver.getaddress("first")
p resolver.each_address("first") { |ip| break ip }
