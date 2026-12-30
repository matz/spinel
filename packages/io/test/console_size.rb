require "io/console/size"

ENV["LINES"] = "50"
ENV["COLUMNS"] = "132"
p IO.default_console_size
p IO.console ? IO.console_size == IO.console.winsize : IO.console_size == [50, 132]

ENV.delete("LINES")
ENV["COLUMNS"] = "0"
p IO.default_console_size

ENV["LINES"] = "-5"
ENV["COLUMNS"] = "90"
p IO.default_console_size
