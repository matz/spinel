# Spinel bundled `open3` -- Open3.capture3 / capture2 / capture2e, and
# Open3.popen3 / popen2 / popen2e.
#
# The child's stdin (stdin_data:), stdout and stderr are files in a private
# temporary directory (Dir.mktmpdir, mode 0700) the spawn redirects to; once
# the child exits they are read back and removed.
# That is the whole difference from CRuby's pipes: output arrives all at once,
# after the process ends, which is what the capture forms return anyway.
# popen3, popen2 and popen2e hold pipes open while the child runs, as CRuby's
# do, with the Thread of Process.detach as wait_thr. pipeline and its kin
# are not here.
require "tmpdir"

module Open3
  # The options that spawn does here, and the ones that CRuby has besides.
  SPAWN_OPTIONS = %w[in out err pgroup chdir close_others unsetenv_others rlimit_cpu rlimit_as].freeze
  OTHER_SPAWN_OPTIONS = %w[umask rlimit_core rlimit_data rlimit_fsize rlimit_memlock rlimit_nofile rlimit_nproc
                           rlimit_rss rlimit_stack].freeze
  private_constant :SPAWN_OPTIONS, :OTHER_SPAWN_OPTIONS

  def self.__check_options(opts, capture)
    opts.each_key do |key|
      next unless key.is_a?(Symbol)
      name = key.to_s
      next if SPAWN_OPTIONS.include?(name)
      raise ArgumentError, "wrong exec option symbol: #{name}" unless OTHER_SPAWN_OPTIONS.include?(name)
      raise NotImplementedError, "Open3 does not have the spawn option #{name}" if capture
    end
  end

  # The descriptors that a key of a redirection means, or none for another option.
  def self.__descriptors(key)
    case key
    when Integer then [key]
    when :in then [0]
    when :out then [1]
    when :err then [2]
    when IO then [key.fileno]
    when Array then key.flat_map { |one| __descriptors(one) }
    else []
    end
  end

  # The caller's options beside the redirections of the capture (own, whose
  # keys win): as in CRuby, no descriptor has two. The value 1 for :err means
  # this process's stdout, which __capture copies for the child.
  def self.__given_options(given, own)
    seen = own.keys.flat_map { |key| __descriptors(key) }
    options = {}
    given.each do |key, value|
      next if own.key?(key)
      fds = __descriptors(key)
      fds.each do |fd|
        raise ArgumentError, "fd #{fd} specified twice" if seen.include?(fd)
        seen << fd
      end
      if fds == [2] && !value.is_a?(Array) && __descriptors(value) == [1]
        options[:err] = 1
      elsif fds == [2]
        options[:err] = value unless !value.is_a?(Array) && __descriptors(value) == [2]
      else
        options[key] = value
      end
    end
    options
  end

  def self.__capture(cmd, stdin_data, merge, keep_err, binmode, given)
    __check_options(given, true)
    own = merge ? { in: 0, [:out, :err] => 1 } : keep_err ? { in: 0, out: 1, err: 2 } : { in: 0, out: 1 }
    given = __given_options(given, own)
    parent_out = nil
    env = nil
    args = cmd.dup
    env = args.shift if args[0].is_a?(Hash)
    # one string with anything a shell would interpret runs through the shell,
    # as Kernel#spawn does
    if args.size == 1 && args[0].is_a?(String) && args[0].match?(/[\s*?{}\[\]<>()~&|\\$;'`"\n#=%]/)
      args = ["/bin/sh", "-c", args[0]]
    end
    # A private copy of the path: the String Dir.mktmpdir answers is shared
    # with every other caller's, so where a program changes one in place
    # the route that hands this one on was refused (#9258). Only the path
    # is read here.
    dir = Dir.mktmpdir("spinel_open3").dup
    outf = File.join(dir, "out")
    errf = File.join(dir, "err")
    inf = stdin_data ? File.join(dir, "in") : nil
    # binmode: reads the child's output as bytes (ASCII-8BIT), as CRuby's
    # binary pipes give it; otherwise it is text, UTF-8
    out = binmode ? "".b : ""
    err = binmode ? "".b : ""
    status = nil
    pid = nil
    begin
      File.write(inf, stdin_data.to_s) if inf
      # no stdin_data: an empty stdin, as CRuby's closed pipe -- the child
      # reads EOF instead of the parent's input. Merged streams: stderr is
      # the child's own stdout, one file seeing both in the order written.
      opts = { out: outf, in: inf || File::NULL }
      if merge
        opts[:err] = [:child, :out]
      elsif keep_err
        opts[:err] = errf
      end
      if given[:err] == 1
        parent_out = STDOUT.dup
        given[:err] = parent_out
      end
      opts = given.merge(opts)
      pid = env ? Process.spawn(env, *args, **opts) : Process.spawn(*args, **opts)
      _, status = Process.waitpid2(pid)
      out = __read(outf, binmode) if File.exist?(outf)
      err = __read(errf, binmode) if !merge && keep_err && File.exist?(errf)
    ensure
      # CRuby's popen_run joins its wait thread in an ensure. A trap that
      # raises after Process.waitpid2 reaped the child leaves no child
      # (Errno::ECHILD), and a second signal in this wait removes the files.
      begin
        Process.waitpid(pid) if pid && status.nil?
      rescue Errno::ECHILD
      ensure
        parent_out&.close
        [outf, errf, inf].each { |f| File.delete(f) if f && File.exist?(f) }
        Dir.rmdir(dir)
      end
    end
    [out, err, status]
  end

  def self.__read(path, binmode) = binmode ? File.binread(path) : File.read(path)

  # capture3(*cmd, stdin_data: nil, chdir: nil) -> [stdout, stderr, status]
  def self.capture3(*cmd, stdin_data: nil, binmode: false, **opts)
    __capture(cmd, stdin_data, false, true, binmode, opts)
  end

  # capture2(*cmd, stdin_data: nil, chdir: nil) -> [stdout, status]; stderr is the parent's
  def self.capture2(*cmd, stdin_data: nil, binmode: false, **opts)
    out, _err, status = __capture(cmd, stdin_data, false, false, binmode, opts)
    [out, status]
  end

  # capture2e(*cmd, stdin_data: nil, chdir: nil) -> [stdout and stderr merged, status]
  def self.capture2e(*cmd, stdin_data: nil, binmode: false, **opts)
    out, _err, status = __capture(cmd, stdin_data, true, true, binmode, opts)
    [out, status]
  end
  # popen3(*cmd, **opts) -> [stdin, stdout, stderr, wait_thr]; with a block,
  # yields the four, then closes the three pipes and joins wait_thr, and
  # answers the block's value. cmd may start with an env Hash, and opts are
  # the options of Process.spawn (chdir:, pgroup:, ...). wait_thr is the
  # Thread of Process.detach: its pid is the child's and its value the
  # Process::Status.
  def self.popen3(*cmd, **opts)
    in_r, in_w = IO.pipe
    in_w.sync = true
    out_r, out_w = IO.pipe
    err_r, err_w = IO.pipe
    wait_thr = __popen_spawn(cmd, opts, { in: in_r, out: out_w, err: err_w }, [in_r, out_w, err_w], [in_w, out_r, err_r])
    if block_given?
      begin
        return yield(in_w, out_r, err_r, wait_thr)
      ensure
        __popen_close([in_w, out_r, err_r])
        wait_thr.join
      end
    end
    [in_w, out_r, err_r, wait_thr]
  end

  # popen2(*cmd, **opts) -> [stdin, stdout, wait_thr]; stderr is the parent's
  def self.popen2(*cmd, **opts)
    in_r, in_w = IO.pipe
    in_w.sync = true
    out_r, out_w = IO.pipe
    wait_thr = __popen_spawn(cmd, opts, { in: in_r, out: out_w }, [in_r, out_w], [in_w, out_r])
    if block_given?
      begin
        return yield(in_w, out_r, wait_thr)
      ensure
        __popen_close([in_w, out_r])
        wait_thr.join
      end
    end
    [in_w, out_r, wait_thr]
  end

  # popen2e(*cmd, **opts) -> [stdin, stdout and stderr merged, wait_thr]: the
  # child's two output streams are one pipe, in the order it writes them
  def self.popen2e(*cmd, **opts)
    in_r, in_w = IO.pipe
    in_w.sync = true
    out_r, out_w = IO.pipe
    wait_thr = __popen_spawn(cmd, opts, { in: in_r, out: out_w, err: out_w }, [in_r, out_w], [in_w, out_r], [[1, :out], [2, :err]])
    if block_given?
      begin
        return yield(in_w, out_r, wait_thr)
      ensure
        __popen_close([in_w, out_r])
        wait_thr.join
      end
    end
    [in_w, out_r, wait_thr]
  end

  # Spawns cmd with the redirections and opts, closes the child's ends of the
  # pipes in this process and answers the Thread of Process.detach. A spawn
  # that raises (Errno::ENOENT for a command that is not there) closes every
  # pipe first, where CRuby leaves them to the GC.
  def self.__popen_spawn(cmd, opts, redirects, child_io, parent_io, twice = [])
    env = cmd[0].is_a?(Hash) ? cmd[0] : nil
    args = env ? cmd.drop(1) : cmd
    # a trailing Hash is the options too, as CRuby takes it (`popen2("pwd", { chdir: "/" })`)
    if args.last.is_a?(Hash)
      opts = args.last.merge(opts)
      args = args[0...-1]
    end
    # popen2e gives one pipe both streams under `[:out, :err]` in CRuby, where an
    # option of either is the spawn's ArgumentError; the other forms let the
    # pipe stand over an option of the same stream, as CRuby assigns it after
    begin
      __check_options(opts, false)
    rescue ArgumentError
      __popen_close(child_io)
      __popen_close(parent_io)
      raise
    end
    twice.each do |fd, key|
      next unless opts.key?(key)
      __popen_close(child_io)
      __popen_close(parent_io)
      raise ArgumentError, "fd #{fd} specified twice"
    end
    # CRuby's popen2e sets the pipe under `[:out, :err]`, over a caller's entry of
    # that key: the pipe stands here too
    opts = opts.reject { |k, _| k.is_a?(Array) && k.map(&:to_s).sort == %w[err out] } unless twice.empty?
    all = opts.merge(redirects)
    begin
      pid = env ? Process.spawn(env, *args, **all) : Process.spawn(*args, **all)
    rescue Exception
      __popen_close(child_io)
      __popen_close(parent_io)
      raise
    end
    wait_thr = Process.detach(pid)
    __popen_close(child_io)
    wait_thr
  end

  def self.__popen_close(ios)
    ios.each { |io| io.close unless io.closed? }
  end
end
