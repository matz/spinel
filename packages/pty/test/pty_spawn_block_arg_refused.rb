# spinel: not-cruby -- CRuby runs the block and answers nil; this package raises NotImplementedError instead (see pty.rb).
# PTY.spawn with a block passed as &blk raises NotImplementedError before anything is
# opened or started, so a program that relies on the block is told rather
# than having its block silently skipped.
require "pty"

def open_fds = Dir.children("/dev/fd").size

before = open_fds
ran = false
begin
  blk = proc { |_r, _w, _pid| ran = true }
  PTY.spawn("echo", "never", &blk)
rescue NotImplementedError => e
  p e.class
end
p ran
p open_fds == before
