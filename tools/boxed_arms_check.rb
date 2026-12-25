#!/usr/bin/env ruby
#
# Boxed-arm check: each name in the respond_to? lists a boxed IO answers
# from (lib/sp_poly_cold.c, the lists tools/boxed_methods_check.rb reads)
# must have a boxed arm. The check writes one program that calls each name
# on an IO read back out of an Array, with 0, 1 and 2 arguments, with and
# without a block, and rescues NoMethodError; a name whose calls all raise
# NoMethodError under bin/spinel has no boxed arm (`x.each { }` on a boxed
# IO, while `x.respond_to?(:each)` is true). The same program runs under
# the reference Ruby ($REF_RUBY, or this Ruby), where at least one call
# per name must run, so each name is
# probed on a receiver that has the method (a pipe, a File, a File::Stat,
# a socket).
#
#   ruby tools/boxed_arms_check.rb      (after `make`; a few seconds)
#
# KNOWN_GAPS only shrinks: a name listed there that now has an arm fails
# the check too, so a fix removes its entry in the same commit.
#
# Exit status: 0 no gap, 1 a gap, 4 the tool's own error.
Encoding.default_external = Encoding::UTF_8
require "open3"
require "shellwords"
require "tmpdir"
require_relative "boxed_methods_check"

module BoxedArmsCheck
  ROOT = File.expand_path("..", __dir__)
  # the receiver each list's names are probed on
  RECEIVERS = {
    "iom" => "pipe", "iom_b" => "pipe", "consolem" => "pipe",
    "statm" => "stat", "statm_b" => "stat",
    "filem" => "file", "filem_b" => "file",
    "basicm" => "tcpserver", "basicm_b" => "tcpserver",
    "ipm" => "tcpserver", "ipm_b" => "tcpserver",
    "unixm" => "unix", "unixm_b" => "unix",
    "udpm" => "udp", "udpm_b" => "udp",
    "socketm" => "socket", "socketm_b" => "socket",
  }.freeze
  # each name is called with 0, 1 and 2 arguments of 0 (a wait_readable
  # timeout of 0 returns at once), each with and without a block: a name
  # with an arm runs at least one of the calls
  ARGCS = [0, 1, 2].freeze
  # argument counts left out because the call blocks on a pipe (no timeout)
  BLOCKING = { "wait_priority" => [0], "wait_readable" => [0], "wait_writable" => [0] }.freeze
  # the argument value for a name whose arm takes only another kind
  ARG_VALUE = { "advise" => ":normal" }.freeze

  KNOWN_GAPS = %w[].freeze

  module_function

  # [[argc, block?]] for each call made for a name
  def forms(name)
    (ARGCS - BLOCKING.fetch(name, [])).product([false, true])
  end

  # [[list, name, receiver]] for each name of each list a boxed IO reads
  def probes(rt)
    BoxedMethodsCheck::IO_LISTS.flat_map do |list|
      names = BoxedMethodsCheck.c_list(rt, list)
      next [] if names.empty?
      recv = RECEIVERS.fetch(list) { raise "no receiver for #{list}; add one to RECEIVERS" }
      names.map { |name| [list, name, recv] }
    end
  end

  def call_text(name, argc, block)
    args = ([ARG_VALUE.fetch(name, "0")] * argc).join(", ")
    blk = block ? " { |*a| }" : ""
    if name.match?(/\A[a-z_]\w*[?!]?\z/)
      "x.#{name}(#{args})#{blk}"
    else
      "x.send(#{[name.to_sym.inspect, args].reject(&:empty?).join(", ")})#{blk}"
    end
  end

  def program(probes, dir)
    path = File.join(dir, "f.txt")
    out = +<<~RUBY
      require "socket"
      require "io/console"
      File.write(#{path.dump}, "ab\\ncd\\n")
      def fresh(kind)
        case kind
        when "stat" then [File.stat(#{path.dump}), 1][0]
        when "file" then [File.open(#{path.dump}, "r+"), 1][0]
        when "tcpserver" then [TCPServer.new("127.0.0.1", 0), 1][0]
        when "unix" then [UNIXSocket.pair[0], 1][0]
        when "udp" then [UDPSocket.new, 1][0]
        when "socket" then [Socket.new(:INET, :DGRAM), 1][0]
        else
          r, w = IO.pipe
          w.write "ab\\ncd\\n"
          w.close
          [r, 1][0]
        end
      end
    RUBY
    probes.each_with_index do |(list, name, recv), i|
      forms(name).each do |argc, block|
        id = "#{i}_#{argc}_#{block ? 1 : 0}"
        out << <<~RUBY
          def probe_#{id}(x)
            #{call_text(name, argc, block)}
          rescue NoMethodError => e
            puts #{"#{list} #{name} #{argc}#{block ? "b" : ""}".dump} if e.name == #{name.to_sym.inspect}
          rescue StandardError, NotImplementedError
          ensure
            begin
              x.close
            rescue StandardError
            end
          end
          probe_#{id}(fresh(#{recv.dump}))
        RUBY
      end
    end
    out
  end

  # names whose calls on one receiver all raised NoMethodError
  def no_arm(lines)
    seen = Hash.new { |h, k| h[k] = [] }
    lines.each do |l|
      list, name, form = l.split(" ")
      seen[[list, name]] << form
    end
    seen.select { |(_, name), got| got.uniq.size == forms(name).size }.keys.map(&:last).uniq
  end

  def problems(spinel_lines, ruby_lines, gaps = KNOWN_GAPS)
    out = no_arm(ruby_lines).map { |n| "IO##{n}: NoMethodError under the reference Ruby too; the probe's receiver lacks the method" }
    missing = no_arm(spinel_lines)
    (missing - gaps).each { |n| out << "IO##{n}: in a boxed respond_to? list, and a boxed IO raises NoMethodError for it" }
    (gaps - missing).each { |n| out << "IO##{n}: in KNOWN_GAPS and a boxed IO runs it; remove it from KNOWN_GAPS" }
    out
  end

  # a probe call that blocks fails the run after `limit` seconds, counted
  # until the command and each process holding its output are done; the
  # kill takes the process group, so a cc that bin/spinel started goes too
  def run_lines(cmd, chdir, limit = 120)
    deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + limit
    left = -> { [deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC), 0].max }
    exe, *args = cmd
    Open3.popen3([exe, exe], *args, chdir: chdir, pgroup: true) do |i, o, e, t|
      done = false
      begin
        i.close
        out = Thread.new { o.read }
        err = Thread.new { e.read }
        [out, err].each { |th| th.report_on_exception = false }
        unless [t, out, err].all? { |th| th.join(left.call) }
          kill_group(t.pid)
          [t, out, err].each { |th| th.join(5) }
          raise "#{File.basename(exe)} ran past #{limit} seconds"
        end
        done = true
        raise "#{cmd.join(" ")} failed (#{t.value.exitstatus}): #{err.value.lines.last(5).join}" unless t.value.success?
        out.value.lines.map(&:chomp)
      ensure
        # an interrupt (^C, a gate's SIGTERM) takes the group down too
        kill_group(t.pid) unless done
      end
    end
  end

  # $REF_RUBY may carry arguments ("ruby -W0"); a program path with a
  # slash resolves against the caller's directory, since run_lines runs it
  # in the temporary directory, and a bare name is looked up in PATH
  def ref_ruby
    return [RbConfig.ruby] unless ENV.key?("REF_RUBY")
    exe, *args = Shellwords.split(ENV["REF_RUBY"])
    raise "REF_RUBY is empty" unless exe
    [exe.include?("/") ? File.expand_path(exe) : exe, *args]
  end

  # a group already gone answers ESRCH; on macOS a group whose members have
  # all exited but are not reaped yet (the parent was just killed, so launchd
  # reaps them later) answers EPERM, and is as dead
  def kill_group(pid)
    Process.kill(:KILL, -pid)
  rescue Errno::ESRCH, Errno::EPERM
  end

  def run
    spinel = File.join(ROOT, "bin/spinel")
    raise "#{spinel} is missing; run make first" unless File.executable?(spinel)
    rt = File.read(File.join(ROOT, "lib/sp_poly_cold.c"))
    found = Dir.mktmpdir("boxed-arms") do |dir|
      src = File.join(dir, "probe.rb")
      File.write(src, program(probes(rt), dir))
      ruby_lines = run_lines([*ref_ruby, src], dir)
      run_lines([spinel, "-O", "0", src, "-o", File.join(dir, "probe")], dir)
      problems(run_lines([File.join(dir, "probe")], dir), ruby_lines)
    end
    found.each { |line| warn "boxed-arms-check: #{line}" }
    puts "boxed-arms-check: #{found.empty? ? "OK" : "#{found.size} problem(s)"}"
    found.empty? ? 0 : 1
  rescue StandardError => e
    warn "boxed-arms-check: #{e.message}"
    4
  end
end

exit BoxedArmsCheck.run if $PROGRAM_NAME == __FILE__
