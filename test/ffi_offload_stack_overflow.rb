# spinel: not-cruby -- offload: is Spinel's own
# The stack runs out in a call that runs on an offload thread. The call's job is
# on the caller's stack, so the SystemStackError comes before the job is handed
# over: raised later, it left the offload thread with memory that the frames
# after it use again. A run that hangs ends at the deadline.
module C
  extend FFI::Library
  ffi_lib FFI::Library::LIBC
  attach_function :usleep, [:uint32], :int, offload: true
end

Thread.new do
  sleep 60
  puts "hung"
  $stdout.flush
  exit!(1)
end

$last = 0
def deep(n, at)
  $last = n
  C.usleep(30_000) if n == at
  deep(n + 1, at) + 1
end

def overflow(at)
  deep(0, at)
rescue SystemStackError
  :raised
end

Thread.new { overflow(-1) }.join
last = $last
answers = (0...100).map do |i|
  Thread.new { [overflow(last - 5 * i), overflow(-1)] }.value   # the second writes over what the first left
end
p answers.uniq
sleep 0.05
p C.usleep(10)
