# Base64's functions are methods like any other: each has a Method object, a
# class that includes Base64 calls them bare, and only CRuby's are there.
require "base64"
p %w[a bb ccc].map(&Base64.method(:strict_encode64))
decode = Base64.method(:decode64)
p decode.call("aGVsbG8="), decode.arity
class Token
  include Base64
  def initialize(s) = @s = s
  def pack = urlsafe_encode64(@s, padding: false)
  def unpack(t) = urlsafe_decode64(t)
end
t = Token.new("\xff\xfe a")
p t.pack, t.unpack(t.pack)
p Base64.singleton_methods.sort
p Base64.respond_to?(:urlsafe_encode64_padded)
begin
  t.encode64("x")
rescue NoMethodError => e
  puts e.message.sub(/#<.*>/, "Token")
end
[nil, 3, :YQ].each do |x|
  begin
    p Base64.decode64(x)
  rescue NoMethodError => e
    puts e.message
  end
  begin
    p Base64.strict_decode64(x)
  rescue NoMethodError => e
    puts e.message
  end
  begin
    p Base64.urlsafe_decode64(x)
  rescue NoMethodError => e
    puts e.message
  end
  begin
    p Base64.strict_encode64(x)
  rescue TypeError => e
    puts e.message
  end
end
include Base64
p encode64("q")
