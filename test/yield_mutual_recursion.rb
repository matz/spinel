class Conn
  def initialize
    @opts = [1, 2, 3]
    @log = []
  end

  def options(*args)
    return @opts if args.empty?

    url, extra, headers = *args
    run_request(:options, url, headers) do |req|
      req << extra if extra
      yield req if block_given?
    end
  end

  def run_request(verb, url, headers)
    req = build_request(verb) do |r|
      r << url if url
      r << headers if headers
      yield(r) if block_given?
    end
    @log << req.size
    req
  end

  def build_request(verb)
    req = [verb, options.size]
    yield(req) if block_given?
    req
  end

  attr_reader :log
end

c = Conn.new
p c.options.size
p c.options("u", "x", "h")
p c.options("u", nil) { |r| r << "blk" }
p c.log

def ping(n)
  return 0 if n == 0
  pong(n - 1) { |v| yield v + 1 }
end

def pong(n)
  return yield(n) if n == 0
  ping(n - 1) { |v| yield v * 2 }
end

p ping(5) { |v| v }

class K
  def self.a(n)
    return yield(100) if n == 0
    b(n - 1) { |v| yield v + 1 }
  end

  def self.b(n)
    return yield(10) if n == 0
    a(n - 1) { |v| yield v * 2 }
  end
end
p K.a(4) { |v| v }

module M
  def self.x(n)
    return yield(1) if n == 0
    y(n - 1) { |v| yield v + 5 }
  end

  def self.y(n)
    return yield(2) if n == 0
    x(n - 1) { |v| yield v * 3 }
  end
end
p M.x(5) { |v| v }
