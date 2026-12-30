require "io/console"

class IO
  def self.default_console_size
    [ENV["LINES"].to_i.nonzero? || 25, ENV["COLUMNS"].to_i.nonzero? || 80]
  end

  def self.console_size
    terminal = IO.console
    terminal ? terminal.winsize : default_console_size
  end
end
