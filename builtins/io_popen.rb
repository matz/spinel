# IO.popen with a block, reading the command's output or writing its input:
# spliced by the parser for a program that calls IO.popen, and reached through the analysis'
# rename (desugar_io_popen_block). CRuby runs the command with its stdout on
# a pipe, yields the read end, closes it and waits for the child, so `$?`
# is the command's status once the block returns. In a write mode the pipe is
# the command's stdin and the block has its write end, synchronous as CRuby's.
# A mode of both ("r+") raises NotImplementedError; the blockless form, which answers the IO and
# reaps on close, keeps the compiler's refusal.
class IO
  def self.__sp_popen(cmd, mode = "r", **opts)
    if mode.include?("+")
      raise NotImplementedError, "IO.popen with mode #{mode.inspect}: only the read and the write modes are supported"
    end
    r, w = IO.pipe
    writes = mode.start_with?("w")
    args = cmd.is_a?(Array) ? cmd : [cmd]
    pid = begin
      writes ? Process.spawn(*args, in: r, **opts) : Process.spawn(*args, out: w, **opts)
    rescue SystemCallError
      w.close
      r.close
      raise
    end
    child, io = writes ? [r, w] : [w, r]
    child.close
    io.sync = true if writes
    io.binmode if mode.include?("b")
    begin
      yield io
    ensure
      io.close
      Process.wait(pid)
    end
  end
end
