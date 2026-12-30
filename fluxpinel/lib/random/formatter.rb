# Spinel has no random/formatter package. Use the receiver’s bytes for
# Random and Random instances. A custom generator can supply gen_random.

class Random
  module Formatter
    ALPHANUMERIC = [*"A".."Z", *"a".."z", *"0".."9"].freeze

    def random_bytes(n = nil) = gen_random(n ? n.to_int : 16)

    def hex(n = nil) = random_bytes(n).unpack1("H*")

    def base64(n = nil) = [random_bytes(n)].pack("m0")

    def urlsafe_base64(n = nil, padding = false)
      s = base64(n).tr("+/", "-_")
      padding ? s : s.delete("=")
    end

    def uuid
      ary = random_bytes(16).unpack("NnnnnN")
      ary[2] = (ary[2] & 0x0fff) | 0x4000
      ary[3] = (ary[3] & 0x3fff) | 0x8000
      format("%08x-%04x-%04x-%04x-%04x%08x", *ary)
    end
    alias uuid_v4 uuid

    def uuid_v7(extra_timestamp_bits: 0)
      case extra_timestamp_bits = Integer(extra_timestamp_bits)
      when 0
        ms = Process.clock_gettime(Process::CLOCK_REALTIME, :millisecond)
        rand = random_bytes(10)
        rand.setbyte(0, rand.getbyte(0) & 0x0f | 0x70)
        rand.setbyte(2, rand.getbyte(2) & 0x3f | 0x80)
        format("%08x-%04x-%s", ms >> 16, ms & 0xffff, rand.unpack("H4H4H12").join("-"))
      when 12
        ms, ns = Process.clock_gettime(Process::CLOCK_REALTIME, :nanosecond).divmod(1_000_000)
        rand = random_bytes(8)
        rand.setbyte(0, rand.getbyte(0) & 0x3f | 0x80)
        format("%08x-%04x-%04x-%s", ms >> 16, ms & 0xffff, 0x7000 | (ns << 12) / 1_000_000, rand.unpack("H4H12").join("-"))
      when 1..11
        ms, ns = Process.clock_gettime(Process::CLOCK_REALTIME, :nanosecond).divmod(1_000_000)
        rand = random_bytes(10)
        sub = (ns << extra_timestamp_bits) / 1_000_000
        low = 12 - extra_timestamp_bits
        rand_a = sub << low | (rand.unpack1("n") & ((1 << low) - 1))
        rand.setbyte(2, rand.getbyte(2) & 0x3f | 0x80)
        format("%08x-%04x-%04x-%s", ms >> 16, ms & 0xffff, 0x7000 | rand_a, rand[2, 8].unpack("H4H12").join("-"))
      else
        raise ArgumentError, "extra_timestamp_bits must be in 0..12"
      end
    end

    def alphanumeric(n = nil, chars: ALPHANUMERIC) = choose(chars, n.nil? ? 16 : n)

    # A limit of nil, 0 or less is none, as in CRuby
    def random_number(limit = 0)
      case limit
      when nil, false then random_unit
      when Float then limit > 0 ? random_unit * limit : random_unit
      when Range
        first, last = limit.begin, limit.end
        raise Errno::EDOM if first.nil? || last.nil?
        if first.is_a?(Float) || last.is_a?(Float)
          span = (last - first).to_f
          return random_unit if span < 0
          first + (limit.exclude_end? ? random_unit : random_below(2**53 + 1) * 2.0**-53) * span
        else
          span = last - first + (limit.exclude_end? ? 0 : 1)
          span > 0 ? first + random_below(span) : random_unit
        end
      else
        n = limit.to_int
        n > 0 ? random_below(n) : random_unit
      end
    end
    alias rand random_number

    private

    def gen_random(n) = bytes(n)

    # n characters of source, each as likely as the others: a draw past the
    # largest multiple of its size is thrown away
    def choose(source, n)
      size = source.length
      out = +""
      return source[0] * n if size == 1
      width = 1
      width += 1 while 256**width < size
      top = 256**width / size * size
      while out.length < n
        random_bytes((n - out.length) * width).bytes.each_slice(width) do |part|
          v = part.inject(0) { |a, b| a << 8 | b }
          out << source[v % size] if v < top && out.length < n
        end
      end
      out
    end

    # An Integer below n, from the bytes
    def random_below(n)
      return 0 if n == 1
      bits = (n - 1).bit_length
      width = (bits + 7) / 8
      mask = (1 << bits) - 1
      loop do
        v = random_bytes(width).unpack1("H*").to_i(16) & mask
        return v if v < n
      end
    end

    # A Float from 0 to below 1
    def random_unit = (random_bytes(8).unpack1("Q") >> 11) * 2.0**-53
  end

  # Keep the builtin rand ahead of the alias in Formatter.
  alias rand rand
  public :rand
  class << self
    alias rand rand
  end
  include Formatter
  extend Formatter
end
