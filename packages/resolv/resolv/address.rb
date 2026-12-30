class Resolv
  class IPv4
    Regex = IPV4_REGEX

    def self.create(arg)
      return arg if arg.is_a?(IPv4)
      raise ArgumentError, "cannot interpret as IPv4 address: #{arg.inspect}" unless arg.is_a?(String) && Regex.match?(arg)
      new(arg.split(".").map(&:to_i).pack("C4"))
    end

    attr_reader :address

    def initialize(address)
      raise ArgumentError, "IPv4 address must be a string" unless address.is_a?(String)
      raise ArgumentError, "IPv4 address expects 4 bytes but #{address.length} bytes" unless address.length == 4
      @address = address
    end

    def to_s = @address.unpack("C4").join(".")

    def inspect = "#<Resolv::IPv4 #{self}>"

    def to_name = DNS::Name.create(@address.unpack("C4").reverse.join(".") + ".in-addr.arpa.")

    def ==(other) = other.is_a?(IPv4) && @address == other.address

    def eql?(other) = self == other

    def hash = @address.hash
  end

  class IPv6
    Regex = IPV6_REGEX

    def self.create(arg)
      return arg if arg.is_a?(IPv6)
      raise ArgumentError, "cannot interpret as IPv6 address: #{arg.inspect}" unless arg.is_a?(String)
      if arg.include?("%") || !Regex.match?(arg)
        raise ArgumentError, "not numeric IPv6 address: #{arg}"
      end
      text = arg
      if (dot = text.index(/\d+\.\d+\.\d+\.\d+\z/))
        four = text[dot..].split(".").map(&:to_i)
        raise ArgumentError, "not numeric IPv6 address: #{arg}" if four.any? { |octet| octet > 255 }
        text = text[0, dot] + format("%x:%x", four[0] << 8 | four[1], four[2] << 8 | four[3])
      end
      head, tail = text.split("::", 2)
      front = head.to_s.split(":").map { |part| part.to_i(16) }
      back = tail.to_s.split(":").map { |part| part.to_i(16) }
      gap = text.include?("::") ? 8 - front.size - back.size : 0
      new((front + [0] * gap + back).pack("n8"))
    end

    attr_reader :address

    def initialize(address)
      raise ArgumentError, "IPv6 address must be 16 bytes" unless address.is_a?(String) && address.length == 16
      @address = address
    end

    # CRuby compresses the first run of at least two zero groups.
    def to_s
      groups = @address.unpack("n8").map { |part| part.to_s(16) }
      groups.join(":").sub(/(^|:)0(:0)+(:|$)/, "::")
    end

    def inspect = "#<Resolv::IPv6 #{self}>"

    def to_name = DNS::Name.create(@address.unpack1("H32").reverse.chars.join(".") + ".ip6.arpa.")

    def ==(other) = other.is_a?(IPv6) && @address == other.address

    def eql?(other) = self == other

    def hash = @address.hash
  end
end
