# A method that splices a yielding one is not forced inline when the setjmp is a `loop`, a `catch`, or
# further splices down: gcc refuses always_inline on it.
class Conn
  attr_reader :log

  def initialize = @log = []

  # Splices __request, which has the rescue.
  def request(req, &blk)
    @log << req
    __request(req, &blk)
  end

  def __request(req, &blk)
    r = Integer(req)
    blk.call(r) unless blk.nil?
    r
  rescue ArgumentError
    @log << "rescued"
    -1
  ensure
    @log << "done"
  end

  def with_body(req, body)
    @log << body unless body.nil?
    request(req)
  end

  def lock(req, body) = with_body(req, body)
  def unlock(req, body) = with_body(req, body)
end

class Walk
  def up_to(n)
    i = 0
    loop do
      i += 1
      raise StopIteration if i > n
      yield i if block_given?
    end
    i
  end

  def find(n)
    catch(:hit) do
      throw :hit, n if n > 2
      yield n if block_given?
      0
    end
  end

  # A yielding method that calls itself.
  def down(n)
    yield n if block_given?
    n > 0 ? down(n - 1) : n
  end

  def loop_one(n, _b) = up_to(n)
  def loop_two(n, b) = loop_one(n, b)
  def loop_three(n, b) = loop_one(n, b)
  def catch_one(n, _b) = find(n)
  def catch_two(n, b) = catch_one(n, b)
  def catch_three(n, b) = catch_one(n, b)
  def down_one(n, _b) = down(n)
  def down_two(n, b) = down_one(n, b)
end

c = Conn.new
p c.lock("1", nil)
p c.unlock("x", "body")
c.request("3") { |x| p x }
p c.log

w = Walk.new
p w.loop_two(2, 1), w.loop_three(3, 1)
w.up_to(2) { |x| p x }
p w.catch_two(2, 1), w.catch_three(3, 1)
w.find(1) { |x| p x }
p w.down_two(3, 1)
w.down(1) { |x| p x }
