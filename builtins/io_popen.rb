# IO.popen, spliced by the parser for a program that calls it, and reached
# through the analysis' rename (desugar_io_popen_block). CRuby runs the
# command with its stdout on a pipe (a read mode), its stdin (a write mode)
# or both (a mode of both, "r+"), and answers the program's end, whose close
# waits for the child, so `$?` is the command's status once it is closed. With
# a block the end is yielded and closed after it. A mode of both talks to the
# child through one connected stream pair, whose #close_write is the child's
# EOF. An encoding suffix the pipe would convert to is the compiler's refusal
# when the mode is a literal, and NotImplementedError when it is not (only
# UTF-8 and BINARY are taken).
class IO
  def self.__sp_fd_number(x)
    x == :in ? 0 : x == :out ? 1 : x == :err ? 2 : x.is_a?(Integer) ? x : x.is_a?(IO) ? x.fileno : nil
  end

  def self.__sp_popen(*a, **opts)
    io = __sp_popen_io(*a, **opts)
    begin
      yield io
    ensure
      io.close
    end
  end

  def self.__sp_popen_io(*a, **opts)
    # IO.popen([env,] cmd, mode = "r", **opts)
    env0 = a.first.is_a?(Hash) ? a.shift : nil
    unless a.size == 1 || a.size == 2
      raise ArgumentError, "wrong number of arguments (given #{a.size + (env0 ? 1 : 0)}, expected 1..3)"
    end
    cmd = a[0]
    mode = a[1] || "r"
    mode = opts.delete(:mode) if opts.key?(:mode)
    if mode.is_a?(Integer)
      # File::RDONLY / WRONLY / RDWR flags, as CRuby's popen takes them
      # (File::BINARY, where the platform has one, is the "b")
      acc = mode & (File::RDONLY | File::WRONLY | File::RDWR)
      access = acc == File::RDWR ? "r+" : acc == File::WRONLY ? "w" : "r"
      access += "b" if File::BINARY != 0 && mode & File::BINARY != 0
      enc = nil
    else
      access, enc = mode.split(":", 2)
    end
    if enc && !%w[UTF-8 BINARY ASCII-8BIT].include?(enc.upcase)
      raise NotImplementedError, "IO.popen with mode #{mode.inspect}: only UTF-8 and BINARY are read as they are"
    end
    raise ArgumentError, "invalid access mode #{access}" unless %w[r w rb wb rt wt r+ w+ rb+ wb+ r+b w+b].include?(access)
    bin = opts.delete(:binmode)
    text = opts.delete(:textmode)
    binary = access.include?("b")
    textual = access.include?("t")
    raise ArgumentError, "textmode specified twice" if textual && !text.nil?
    if (binary && !text.nil?) || ((textual || text) && !bin.nil?)
      raise ArgumentError, "both textmode and binmode specified"
    end
    raise ArgumentError, "binmode specified twice" if binary && !bin.nil?
    both = access.include?("+")
    writes = access.start_with?("w") && !both
    # an Array command may lead with an env Hash and end with an options Hash
    list = Array.try_convert(cmd)
    args = list ? list.dup : [cmd]
    env = args.first.is_a?(Hash) ? args.shift : nil
    env = env ? env0.merge(env) : env0 if env0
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
    # (a list never goes to a shell, one of a single name too: as [name, argv0]
    # spawn runs the program of that name, which converts once here)
    if list && args.size == 1
      name = String.try_convert(args[0]) || args[0] unless (pair = Array.try_convert(args[0]))
      args[0] = pair || [name, name]
    end
    # the pipe is the command's stdin (or stdout, or both): an option for
    # that descriptor too is CRuby's ArgumentError, before anything is opened
    taken = both ? [0, 1] : [writes ? 0 : 1]
    opts.each_key do |k|
      (k.is_a?(Array) ? k : [k]).each do |x|
        n = __sp_fd_number(x)
        raise ArgumentError, "fd #{n} specified twice" if taken.include?(n)
      end
    end
    if both
      io, child = Process.__sp_popen_duplex
    else
      r, w = IO.pipe
      child, io = writes ? [r, w] : [w, r]
    end
    pid = begin
      io.binmode if binary || bin
      io.set_encoding(enc) if enc
      # (Spinel's own spawn of IO.popen: it takes the keys that are no spawn
      # option, as CRuby's popen, and a program's own Process.spawn never runs)
      if both
        env ? Process.__sp_popen_spawn(env, *args, in: child, out: child, **opts) : Process.__sp_popen_spawn(*args, in: child, out: child, **opts)
      elsif env
        writes ? Process.__sp_popen_spawn(env, *args, in: child, **opts) : Process.__sp_popen_spawn(env, *args, out: child, **opts)
      else
        writes ? Process.__sp_popen_spawn(*args, in: child, **opts) : Process.__sp_popen_spawn(*args, out: child, **opts)
      end
    rescue Exception
      # (any failure to start it: a redirect it refuses too)
      io.close
      child.close
      raise
    end
    child.close
    io.sync = true if writes || both
    # (the handle the close reaps the child through, as an IO)
    Process.__sp_popen_attach(io, pid)
  end
end
