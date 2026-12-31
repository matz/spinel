# spinel: gc-stress
# A stack overflow in peeraddr, remote_address, getpeername, or stat leaves
# the descriptor closed after close (IO.for_fd raises EBADF) and a Thread#raise
# to the same thread arrives.
require "socket"

class Stop < StandardError; end

def at(n, op)
  n == 0 ? (op.call; 0) : at(n - 1, op) + 1
end

def run_depth(srv, depth, &blk)
  c = TCPSocket.new("127.0.0.1", srv.addr[1])
  s = srv.accept
  fd = s.fileno
  ready = Queue.new
  t = Thread.new do
    r = begin
      at(depth, -> { blk.call(s) })
      :ok
    rescue SystemStackError
      :raised
    end
    s.close
    free = begin
      IO.for_fd(fd, autoclose: false)
      false
    rescue Errno::EBADF, ArgumentError
      # (ArgumentError: the scheduler opened its own pipe at the number just freed)
      true
    end
    ready << [r, free]
    begin
      sleep 5
      ready << false
    rescue Stop
      ready << true
    end
  end
  got = ready.pop
  t.raise(Stop)
  got << ready.pop
  t.join
  c.close
  got
end

def check_op(label, srv, &blk)
  lo = 0
  hi = 64
  while run_depth(srv, hi, &blk)[0] == :ok
    lo = hi
    hi *= 2
  end
  while hi - lo > 1
    mid = (lo + hi) / 2
    run_depth(srv, mid, &blk)[0] == :ok ? lo = mid : hi = mid
  end
  all_free = true
  all_arrived = true
  saw_ok = false
  saw_raised = false
  (-4...40).each do |d|
    how, free, arrived = run_depth(srv, hi + d, &blk)
    saw_ok = true if how == :ok
    saw_raised = true if how == :raised
    all_free = false unless free
    all_arrived = false unless arrived
  end
  puts "#{label}: ok=#{saw_ok} raised=#{saw_raised} free=#{all_free} arrived=#{all_arrived}"
end

srv = TCPServer.new("127.0.0.1", 0)
check_op("peeraddr(true)", srv) { |s| s.peeraddr(true) }
check_op("peeraddr(false)", srv) { |s| s.peeraddr(false) }
check_op("remote_address", srv) { |s| s.remote_address }
check_op("getpeername", srv) { |s| s.getpeername }
check_op("stat", srv) { |s| s.stat }
srv.close
