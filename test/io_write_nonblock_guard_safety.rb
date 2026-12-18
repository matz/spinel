def only_wait_readable(io, bytes)
  w = io.write_nonblock(bytes, exception: false)
  return 0 if w == :wait_readable

  w
end

def conditional_write(io, flag, bytes)
  if flag
    w = io.write_nonblock(bytes, exception: false)
  end
  return 0 if w == :wait_writable

  w
end

def case_fallthrough(io, bytes)
  w = io.write_nonblock(bytes, exception: false)
  case w
  when Object
    nil
  when :wait_writable
    return 0
  end
  w
end

def reassigned_write(io, bytes)
  w = io.write_nonblock(bytes, exception: false)
  return 0 if w == :wait_writable

  w = :later
  w
end

r, w = IO.pipe
chunk = "x" * 65536
while w.write_nonblock(chunk, exception: false) != :wait_writable
end

p only_wait_readable(w, "a")
p conditional_write(w, false, "a")
p case_fallthrough(w, "a")

r.read_nonblock(65536)
p reassigned_write(w, "a")

r.close
w.close
