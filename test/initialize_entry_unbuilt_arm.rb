# OptionParser builds each switch with `(style || default_style).new(...)`,
# a `new` on a Class value whose arms cover every class. PP, which pp.rb
# defines over PrettyPrint where the load record cannot place it, is one
# of them, but no switch is a PP: its arm takes no initialize entry,
# since nothing would reach one.
require "optparse"
def parse(argv)
  o = { v: false }
  OptionParser.new { |op| op.on("-v") { o[:v] = true } }.parse!(argv)
  o
end
p parse(["-v"]), parse([])
