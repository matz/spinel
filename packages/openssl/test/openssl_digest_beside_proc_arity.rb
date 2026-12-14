require "openssl"

# Loading openssl adds no `arity` of its own, so a boxed Proc or Method's
# arity still compares as the Integer it is.
class Listener
  def initialize(callback)
    @callback = callback
  end

  def notify(x)
    if @callback.arity == 1
      @callback.call(x)
    else
      @callback.call(x, x)
    end
    nil
  end
end

def two(a, b)
  puts "two #{a} #{b}"
end

Listener.new(->(a) { puts "one #{a}" }).notify(1)
Listener.new(method(:two)).notify(2)
puts OpenSSL::Digest.respond_to?(:arity)
puts OpenSSL::Digest.new("SHA256").hexdigest("a")[0, 8]
