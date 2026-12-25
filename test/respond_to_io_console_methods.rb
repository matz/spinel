require "io/console"
p IO.respond_to?(:console), $stdout.respond_to?(:winsize), $stdout.respond_to?(:raw)
p IO.respond_to?(:console_size) 
