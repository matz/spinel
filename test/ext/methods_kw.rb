# --ext-class fixture: methods with keyword parameters, which a host calls
# by name with the keywords of the call in a Hash (methods_kw_host.c): an
# optional keyword, required keywords only, keywords after optional and
# rest positional parameters, a `**rest`, a block with a keyword, a
# singleton method, an initialize with keywords, and a class that inherits
# that initialize and defines a method again. A method with no keyword
# parameter takes the Hash of a host as its last positional argument, a
# method with `**nil` refuses it, and a private method with a keyword
# stays out of the table.
module ExtKw
  class Mailer
    def initialize(host:, port: 25)
      @host = host
      @port = port
    end

    def deliver(message, retries: 3)
      "#{@host}:#{@port} #{message} x#{retries}"
    end

    def need(to:, from:)
      "#{from}->#{to}"
    end

    def mixed(a, b = 1, *r, k:, o: 2, **rest)
      "a=#{a} b=#{b} r=#{r.size} k=#{k} o=#{o} rest=#{rest.keys.map(&:to_s).sort.join(',')}"
    end

    def parts(n = 2, sep: "-")
      out = []
      n.times { |i| out << yield(i).to_s }
      out.join(sep)
    end

    def self.local(port: 2525)
      new(host: "localhost", port: port)
    end

    # no keyword parameter: a Hash of the host is the positional argument
    def plain(h)
      h.keys.map(&:to_s).sort.join(",")
    end

    # `**nil`: no keyword is accepted. A Hash of the host is its positional
    # argument, and the same Hash as the keywords of the call is refused.
    def strict(options = {}, **nil)
      options.keys.map(&:to_s).sort.join(",")
    end

    def secret(k: 1)
      k
    end
    private :secret
  end

  class Bulk < Mailer
    def deliver(message, retries: 1, tag: "bulk")
      "[#{tag}] " + super(message, retries: retries)
    end
  end

  # the calls of the program itself keep their answers
  def self.check
    m = Mailer.local
    [m.deliver("in"), m.need(to: "a", from: "b"), m.mixed("s", k: 2), m.parts(sep: "+") { |i| i * 2 },
     Bulk.new(host: "b", port: 1).deliver("x", tag: "t")].join(" | ")
  end
end
