# IO#raw, IO#raw!, IO#noecho, IO#cooked and IO#cooked! of io/console:
# non-tty/closed/File::Stat error handling and keyword validation run on every
# platform (using File::NULL), and PTY mode/VTIME/restore checks run where pty
# is available.
p $stdin.respond_to?(:raw), $stdin.respond_to?(:noecho), $stdin.respond_to?(:cooked)
require "io/console"
p $stdin.respond_to?(:raw), $stdin.respond_to?(:raw!), $stdin.respond_to?(:noecho),
  $stdin.respond_to?(:cooked), $stdin.respond_to?(:cooked!)

ran = false
tries = [
  -> { $stdin.raw { ran = true } },
  -> { $stdin.raw(intr: true, min: 0, time: 0) { ran = true } },
  -> { $stdin.raw(min: nil, time: 0.1) { ran = true } },
  -> { $stdin.raw!(intr: true) },
  -> { $stdin.noecho { ran = true } },
  -> { $stdin.cooked { ran = true } },
  -> { $stdin.cooked! },
  -> { File.open(__FILE__) { |f| f.raw { ran = true } } },
]
tries.each do |t|
  begin
    t.call
    puts "set"
  rescue SystemCallError => e
    puts e.class
  end
end
p ran

# File::Stat is not an IO: io/console methods must not match it
st = File.stat(File::NULL)
p [:stat_resp, st.respond_to?(:raw), st.respond_to?(:cooked!)]
[
  [:stat_raw, -> { st.raw {} }],
  [:stat_cooked_bang, -> { st.cooked! }],
].each do |tag, fn|
  begin
    fn.call
  rescue => e
    p [tag, e.class]
  end
end

# Keyword validation runs before ENOTTY / closed IOError, and blockless calls
# check closed / tty before raising LocalJumpError (CRuby parity)
File.open(File::NULL) do |f|
  [
    [:nontty_badkw, -> { f.raw(bad: 1) {} }],
    [:nontty_badmin, -> { f.raw(min: "x") {} }],
    [:nontty_badtime, -> { f.raw(time: "x") {} }],
    [:nontty_bigmin, -> { f.raw(min: 2**40) {} }],
    [:nontty_bigtime, -> { f.raw(time: 2**40) {} }],
    # Just below 2**31 after scaling. A double rounds up and raises RangeError.
    [:nontty_ratmin, -> { f.raw(min: Rational(2**60 - 1, 2**29)) {} }],
    [:nontty_rattime, -> { f.raw(time: Rational(2**60 - 1, 10 * 2**29)) {} }],
    [:nontty_inftime, -> { f.raw(time: Float::INFINITY) {} }],
    [:nontty_nantime, -> { f.raw(time: Float::NAN) {} }],
    [:nontty_cookedkw, -> { f.cooked(intr: true) {} }],
    [:nontty_noblock_raw, -> { f.raw }],
    [:nontty_noblock_cooked, -> { f.cooked }],
  ].each do |tag, fn|
    begin
      fn.call
    rescue => e
      p [tag, e.class]
    end
  end

  f.close
  [
    [:closed_raw, -> { f.raw {} }],
    [:closed_raw_noblock, -> { f.raw }],
    [:closed_rawbang, -> { f.raw! }],
    [:closed_cooked, -> { f.cooked {} }],
    [:closed_cookedbang, -> { f.cooked! }],
    [:closed_badkw, -> { f.raw(bad: 1) {} }],
  ].each do |tag, fn|
    begin
      fn.call
    rescue => e
      p [tag, e.class]
    end
  end
end

has_pty = begin
  require "pty"
  true
rescue LoadError
  false
end

def nested_noecho(io, depth)
  raise "bottom" if depth == 0
  io.noecho { nested_noecho(io, depth - 1) }
end

if has_pty
  PTY.open do |m, s|
    begin
      nested_noecho(s, 24)
    rescue RuntimeError => e
      p [:nested_noecho, e.message]
    end
    # The slave echoes input to the master again after exceptional unwind.
    m.write("echo\n")
    p [:nested_echo_restored, s.gets, !IO.select([m], nil, nil, 1).nil?]
    m.read_nonblock(64) while IO.select([m], nil, nil, 0.02)

    # raw(min: 0, time: 1) sets VTIME = 10 tenths (1.0s), not 1 tenth (0.1s)
    s.raw(min: 0, time: 1) do |io|
      p [:raw_yield, io.equal?(s)]
      t0 = Process.clock_gettime(Process::CLOCK_MONOTONIC)
      r = begin
        s.sysread(1)
      rescue EOFError
        :eof
      end
      dt = Process.clock_gettime(Process::CLOCK_MONOTONIC) - t0
      p [:vtime_1s, r, dt >= 0.5]
    end

    # sub-second Float time: (0.1s -> VTIME = 1 tenth)
    s.raw(min: 0, time: 0.1) do
      t0 = Process.clock_gettime(Process::CLOCK_MONOTONIC)
      r = begin
        s.sysread(1)
      rescue EOFError
        :eof
      end
      dt = Process.clock_gettime(Process::CLOCK_MONOTONIC) - t0
      p [:vtime_01s, r, dt >= 0.05 && dt < 0.5]
    end

    # nil and negative keyword values leave settings unchanged
    s.raw(min: nil, time: -1, intr: true) do
      m.write("a")
      p [:raw_nil_neg_opts, s.readpartial(1)]
    end

    # noecho suppresses echo while keeping canonical line reading
    s.noecho do |io|
      m.write("secret\n")
      p [:noecho_read, io.equal?(s), s.gets]
      p [:noecho_silent, IO.select([m], nil, nil, 0.05).nil?]
    end

    # raw! persists; cooked temporarily restores canonical mode; cooked! persists
    p [:raw_bang_ret, s.raw!.equal?(s)]
    m.write("q")
    p [:after_raw_bang, s.readpartial(1)]

    s.cooked do |io|
      m.write("line\n")
      p [:inside_cooked, io.equal?(s), s.gets]
    end
    m.read_nonblock(64) while IO.select([m], nil, nil, 0.02)

    m.write("z")
    p [:restored_raw_after_cooked, s.readpartial(1)]
    p [:cooked_bang_ret, s.cooked!.equal?(s)]

    # exception unwind and blockless call on a real tty both restore mode
    begin
      s.raw { raise "boom" }
    rescue RuntimeError
    end
    begin
      s.raw
    rescue LocalJumpError => e
      p [:pty_noblock, e.class]
    end
    m.write("done\n")
    p [:restored_after_unwind, s.gets]
  end

  # Use a fresh PTY so no earlier echo can make the master readable.
  PTY.open do |m, s|
    # A closed wrapper cannot restore even if the slave is still open.
    wrapper = IO.for_fd(s.fileno, autoclose: false)
    begin
      wrapper.noecho { |io| io.close }
    rescue IOError => e
      p [:closed_wrapper, e.class, e.message]
    end
    m.write("wrapped\n")
    p [:slave_after_close, s.gets, !IO.select([m], nil, nil, 0.1).nil?]
  end
end
