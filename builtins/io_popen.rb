# IO.popen with a block, reading the command's output or writing its input:
# spliced by the parser for a program that calls IO.popen, and reached through the analysis'
# rename (desugar_io_popen_block). CRuby runs the command with its stdout on
# a pipe, yields the read end, closes it and waits for the child, so `$?`
# is the command's status once the block returns. In a write mode the pipe is
# the command's stdin and the block has its write end, synchronous as CRuby's.
# A mode of both ("r+") raises NotImplementedError; the blockless form, which answers the IO and
# reaps on close, keeps the compiler's refusal, as does an encoding suffix the
# pipe would convert to (only UTF-8 and BINARY are taken).
class IO
  def self.__sp_fd_number(x)
    x == :in ? 0 : x == :out ? 1 : x == :err ? 2 : x.is_a?(Integer) ? x : x.is_a?(IO) ? x.fileno : nil
  end

  def self.__sp_popen(cmd, mode = "r", **opts)
    access, enc = mode.split(":", 2)
    if access.include?("+")
      raise NotImplementedError, "IO.popen with mode #{mode.inspect}: only the read and the write modes are supported"
    end
    raise ArgumentError, "invalid access mode #{access}" unless %w[r w rb wb rt wt].include?(access)
    writes = access.start_with?("w")
    # an Array command may lead with an env Hash and end with an options Hash
    args = cmd.is_a?(Array) ? cmd.dup : [cmd]
    env = args.first.is_a?(Hash) ? args.shift : nil
    if args.last.is_a?(Hash)
      inner = args.pop
      given = []
      opts.each_key { |k| (k.is_a?(Array) ? k : [k]).each { |x| given << __sp_fd_number(x) } }
      inner.each_key do |k|
        (k.is_a?(Array) ? k : [k]).each do |x|
          n = __sp_fd_number(x)
          if n.nil?
            raise ArgumentError, "#{x} option specified twice" if x.is_a?(Symbol) && opts.key?(x)
          elsif given.include?(n)
            raise ArgumentError, "fd #{n} specified twice"
          end
        end
      end
      opts = inner.merge(opts)
    end
    # the pipe is the command's stdin (or stdout): an option for that
    # descriptor too is CRuby's ArgumentError, before anything is opened
    fd = writes ? 0 : 1
    opts.each_key do |k|
      (k.is_a?(Array) ? k : [k]).each do |x|
        raise ArgumentError, "fd #{fd} specified twice" if __sp_fd_number(x) == fd
      end
    end
    r, w = IO.pipe
    pid = begin
      if env
        writes ? Process.spawn(env, *args, in: r, **opts) : Process.spawn(env, *args, out: w, **opts)
      else
        writes ? Process.spawn(*args, in: r, **opts) : Process.spawn(*args, out: w, **opts)
      end
    rescue Exception
      # (any failure to start it: a redirect it refuses too)
      w.close
      r.close
      raise
    end
    child, io = writes ? [r, w] : [w, r]
    child.close
    io.sync = true if writes
    io.binmode if access.include?("b") || (enc && %w[BINARY ASCII-8BIT].include?(enc.upcase))
    begin
      yield io
    ensure
      io.close
      Process.wait(pid)
    end
  end
end
