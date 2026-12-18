class Writer
  def initialize(io)
    @io = io
  end

  def send_some(bytes)
    written = @io.write_nonblock(bytes, exception: false)
    if written == :wait_writable || written == :wait_readable
      return 0
    end
    count = 0
    count += written
    count
  rescue IOError
    -1
  end

  def send_rev_else(bytes)
    w = @io.write_nonblock(bytes, exception: false)
    if :wait_writable == w
      0
    else
      w + 1
    end
  end

  def send_unless(bytes)
    w = @io.write_nonblock(bytes, exception: false)
    unless w == :wait_writable
      return w + 2
    end
    0
  end

  def send_sym_guard(bytes)
    w = @io.write_nonblock(bytes, exception: false)
    return 0 if w.is_a?(Symbol)

    w + 3
  end

  def send_int_guard(bytes)
    w = @io.write_nonblock(bytes, exception: false)
    return 0 unless w.is_a?(Integer)

    w + 4
  end

  def send_case(bytes)
    w = @io.write_nonblock(bytes, exception: false)
    case w
    when :wait_writable, :wait_readable
      0
    else
      w + 5
    end
  end

  def send_loop(bytes)
    total = 0
    done = false
    while !done
      w = @io.write_nonblock(bytes, exception: false)
      break if w == :wait_writable

      total += w
      done = true
    end
    total
  end
end

r, w = IO.pipe
wr = Writer.new(w)
puts wr.send_some("hi")
puts wr.send_rev_else("abc")
puts wr.send_unless("de")
puts wr.send_sym_guard("f")
puts wr.send_int_guard("gh")
puts wr.send_case("ijk")
puts wr.send_loop("lmno")

# Fill pipe until write_nonblock returns :wait_writable, then verify guard path
chunk = "x" * 65536
while w.write_nonblock(chunk, exception: false) != :wait_writable
end
puts wr.send_some("z")
puts wr.send_case("z")

r.close
w.close
