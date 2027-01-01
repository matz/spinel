# `require "io/console"`: the rest of CRuby's io/console, beside what the
# runtime gives a program that requires it (IO.console, winsize, winsize=,
# raw, raw!, noecho, cooked, cooked! and getch, lib/sp_io.c). Each method
# here does what CRuby's ext/io/console/console.c does on a POSIX system:
# the cursor and screen methods write the VT100 sequences it writes, and
# echo?, echo= and the flushes go to the terminal's settings through
# SpinelConsole. console_mode (a ConsoleMode of the settings) and
# check_winsize_changed (Windows) are not here.
class IO
  module SpinelConsole
    native_lib "io/console"
    native_func :echo_p, [:int], :int, "sp_io_console_echo_p"
    native_func :echo_set, [:int, :int], :int, "sp_io_console_echo_set"
    native_func :tcflush, [:int, :int], :int, "sp_io_console_flush"

    # console.c's mode_in_range: nil is 0, else an Integer in 0..high. (The
    # helpers take names no IO method has: a program's own `mode` or
    # `flush` would answer a boxed IO's call of the builtin.)
    def self.mode_in_range(val, high, name)
      return 0 if val.nil?
      unless val.is_a?(Integer) && val >= 0 && val <= high
        raise ArgumentError, "wrong #{name} mode: #{val}"
      end
      val
    end

    # console.c's console_move: one sequence for the line, one for the column
    def self.move(io, y, x)
      if x != 0 || y != 0
        s = +""
        s << "\e[#{y.abs}#{y < 0 ? "A" : "B"}" if y != 0
        s << "\e[#{x.abs}#{x < 0 ? "D" : "C"}" if x != 0
        io.write(s)
        io.flush
      end
      io
    end
  end

  def echo?
    SpinelConsole.echo_p(fileno) != 0
  end

  def echo=(flag)
    SpinelConsole.echo_set(fileno, flag ? 1 : 0)
    self
  end

  def iflush
    SpinelConsole.tcflush(fileno, 0)
    self
  end

  def oflush
    SpinelConsole.tcflush(fileno, 1)
    self
  end

  def ioflush
    SpinelConsole.tcflush(fileno, 2)
    self
  end

  def beep
    write("\a")
    flush
    self
  end

  def goto(line, column)
    write("\e[#{line.to_int + 1};#{column.to_int + 1}H")
    self
  end

  def cursor=(pos)
    raise TypeError, "no implicit conversion of #{pos.class} into Array" unless pos.respond_to?(:to_ary)
    pos = pos.to_ary
    raise ArgumentError, "expected 2D coordinate" unless pos.size == 2
    goto(pos[0], pos[1])
  end

  def goto_column(column)
    write("\e[#{column.to_int + 1}G")
    self
  end

  def cursor_up(n) = SpinelConsole.move(self, -n.to_int, 0)
  def cursor_down(n) = SpinelConsole.move(self, n.to_int, 0)
  def cursor_left(n) = SpinelConsole.move(self, 0, -n.to_int)
  def cursor_right(n) = SpinelConsole.move(self, 0, n.to_int)

  # The terminal's answer to "\e[6n" is "\e[LINE;COLUMNR", one-based; it is
  # read in raw mode, as CRuby reads it. The read stops at the first byte
  # that cannot belong to that answer (taking that byte, as CRuby's does),
  # and the answer is then nil; the rest of what was typed stays unread.
  def cursor
    raw do |io|
      io.write("\e[6n")
      io.flush
      ans = +""
      result = nil
      while (c = io.getc)
        fits = case ans.size
               when 0 then c == "\e"
               when 1 then c == "["
               else c.match?(/\A[0-9;R]\z/)
               end
        break unless fits
        ans << c
        if c == "R"
          m = /\A\e\[(\d+);(\d+)R\z/.match(ans)
          result = [m[1].to_i - 1, m[2].to_i - 1] if m
          break
        end
      end
      result
    end
  end

  def erase_line(mode)
    write("\e[#{SpinelConsole.mode_in_range(mode, 2, "line erase")}K")
    self
  end

  def erase_screen(mode)
    write("\e[#{SpinelConsole.mode_in_range(mode, 3, "screen erase")}J")
    self
  end

  def clear_screen
    erase_screen(2)
    goto(0, 0)
  end

  def scroll_forward(n)
    n = n.to_int
    write("\e[#{n.abs}#{n < 0 ? "T" : "S"}") if n != 0
    self
  end

  def scroll_backward(n) = scroll_forward(-n.to_int)

  # The line read without echo, up to "\n" whatever $/ is, and chomped of
  # it; the prompt and the newline after it written to the IO itself, or to
  # $stderr when the IO is $stdin, as console.c's getpass writes them. (The
  # reads name their IO: a bare `gets` here was Kernel's, which reads
  # $stdin.)
  def getpass(prompt = nil)
    wio = equal?($stdin) ? $stderr : self
    wio.write(prompt) if prompt
    wio.flush
    begin
      str = noecho { |io| io.gets("\n") }
    ensure
      wio.write("\n")
    end
    str.chomp!("\n") if str
    str
  end
end
