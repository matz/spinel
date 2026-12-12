# A Method of a Kernel function with fewer arguments than the function
# takes: CRuby's ArgumentError. A receiver that may be Kernel itself, with a
# name the run time gives, compiles though Kernel's arm has too few.
class Rec
  def go = 1
end
class Inv
  def initialize(r, s) = (@r = r; @s = s)
  def params = @r.method(@s).parameters
  def run = (@r.method(@s).call rescue "#{$!.class}: #{$!.message}")
end
recs = [Rec.new, Kernel]
names = %w[go select putc]
p Inv.new(recs[ARGV.size], names[ARGV.size]).params
%w[select putc].each { |s| p Inv.new(recs[ARGV.size], s).run }

r = [Object.new, 1][ARGV.size]
q = r.method(:putc)
p((q.call rescue "#{$!.class}: #{$!.message}"))
