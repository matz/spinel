# io/console's cooked!, cooked { } and getch on a handle that is no
# terminal: each raises tcgetattr's Errno, as CRuby's does.
require "io/console"

File.open(__FILE__) do |f|
  [-> { f.cooked! }, -> { f.cooked { 1 } }, -> { f.getch }, -> { f.getch(intr: true) },
   -> { f.raw! }, -> { f.noecho { 2 } }].each do |op|
    op.call
    p :no_error
  rescue SystemCallError => e
    p e.class
  end
end
p [STDIN.respond_to?(:getch), STDIN.respond_to?(:cooked), STDIN.respond_to?(:cooked!)]
io = [STDIN, 1].first
p [io.respond_to?(:getch), io.respond_to?(:cooked)]
