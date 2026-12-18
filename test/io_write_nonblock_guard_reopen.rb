class IO
  def write_nonblock(bytes, exception: true)
    "custom:#{bytes}"
  end
end

def send_reopened(io, bytes)
  written = io.write_nonblock(bytes, exception: false)
  return 0 if written == :wait_writable

  written
end

r, w = IO.pipe
puts send_reopened(w, "ok")
r.close
w.close
