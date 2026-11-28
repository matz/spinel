# a method that returns an object without a block and the block's value with one
# (`connect { |c| }`): at the site that gives no block, the tail past the
# early return, and a `return yield(c)` through ensure, never reach the slot
# typed for the object. The C assigned the String to the object slot, and the
# ensure form was refused.
class Conn
  def name = "conn"
  def close = 0
end
module Q
  def self.connect
    c = Conn.new
    return c if !block_given?
    r = yield c
    c.close
    r
  end
end
Q.connect.close
puts Q.connect { |k| k.name + "!" }
module R
  def self.connect
    c = Conn.new
    return c if !block_given?
    begin
      return yield(c)
    ensure
      c.close
    end
  end
end
p R.connect.name
puts R.connect { |k| k.name + "?" }
