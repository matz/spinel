# Digest::Instance#<< is #update under another name, as CRuby's extension
# defines both on one function: the same method, and the same
# not-implemented error on a class that defines neither.
require "digest"

puts Digest::Instance.instance_method(:update) == Digest::Instance.instance_method(:<<)

class Bare
  include Digest::Instance
end
begin
  Bare.new << "x"
rescue RuntimeError => e
  puts e.message
end

d = Digest::SHA256.new
d << "a" << "bc"
puts d.hexdigest == Digest::SHA256.hexdigest("abc")
