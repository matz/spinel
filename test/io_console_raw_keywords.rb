# io/console's keyword forms: `raw(intr: true) { }` keeps the interrupt keys
# live in raw mode, `raw(min: 0, time: 0, &:getbyte)` reads what is there
# without waiting, and `raw!(intr: false)` sets the mode for good. On a
# terminal the modes take and the settings come back as before (checked
# under a pseudo-terminal by hand; the test harness has none). On anything
# else the mode cannot be read: CRuby raises the OS's errno (Errno::ENOTTY,
# or Errno::ENODEV for macOS's /dev/null) and the block does not run.
# Before, the keyword forms were refused on a typed handle and raised
# NoMethodError on one held boxed.
require "io/console"

def not_a_tty?(e) = e.is_a?(Errno::ENOTTY) || e.is_a?(Errno::ENODEV)

File.open(File::NULL) do |f|
  ran = false
  begin
    f.raw(intr: true) { ran = true }
  rescue SystemCallError => e
    p [not_a_tty?(e), ran]
  end
  begin
    f.raw(min: 0, time: 0, &:getbyte)
  rescue SystemCallError => e
    p [not_a_tty?(e), ran]
  end
  begin
    f.raw!(intr: false)
  rescue SystemCallError => e
    p [not_a_tty?(e), ran]
  end
  begin
    f.noecho(intr: true) { ran = true }
  rescue ArgumentError, SystemCallError => e
    p [e.class == ArgumentError || not_a_tty?(e), ran]
  end
end

io = [1, File.open(File::NULL)][ARGV.size + 1]
begin
  io.raw(intr: true) { |x| p x.class }
rescue SystemCallError => e
  p not_a_tty?(e)
end
begin
  io.raw!(intr: true)
rescue SystemCallError => e
  p not_a_tty?(e)
end
