# close on a StringIO read out of a mixed Array answers nil, as on one whose
# class is known: it answered whatever the result's slot held.
require "stringio"

def io = [StringIO.new(+"ab"), 1].first

p io.close
x = io
y = x.close
p y
p y.nil?
p x.closed?
p x.close
p [io, StringIO.new(+"cd")].map { |e| e.close }
z = io
p(z&.close)
z.close
p (z.closed? ? z.close : 1)
p [StringIO.new(+"a"), nil].map { |e| e&.close }
